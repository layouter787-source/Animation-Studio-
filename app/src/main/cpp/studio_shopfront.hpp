// Colar da área de transferência, e a página da loja aberta por cima da app. Tudo em C++, por JNI, no fio da interface (como em studio_keyboard.hpp).
// A janela da app é toda nossa e o Android não desenha lá nada dele: por isso a página vai numa janela à parte (um Dialog). Sem código Java não se
// recebem avisos dele: pergunta-se, enquanto está aberta, se já a fecharam e se a chave da compra já aparece na página.
// Na versão para a Google Play (STUDIO_SHOP 0) só existe o colar.
#pragma once
#include <android/looper.h>
#include <android/native_activity.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>

#include "studio_java.hpp"
#include "studio_lang.hpp"
#include "studio_pro.hpp"

namespace studio::shopfront {

class Window {
public:
    void start(ANativeActivity* activity, ALooper* app) {
        ALooper* looper = java::mainLooper();
        if (!looper) return;
        activity_ = activity;
        app_ = app;
        fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (fd_ >= 0 && ALooper_addFd(looper, fd_, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, &Window::called, this) == 1) return;
        if (fd_ >= 0) close(fd_);
        fd_ = -1;
    }
    /** Ao sair: o fio da interface está parado à espera deste. */
    void stop() {
        if (fd_ < 0) return;
        ALooper_removeFd(java::mainLooper(), fd_);
        std::lock_guard<std::mutex> g(m_);
        close(fd_);
        fd_ = -1;
#if STUDIO_SHOP
        if (JNIEnv* e = java::here()) forget(e);
#endif
    }
    bool busy() {
        std::lock_guard<std::mutex> g(m_);
#if STUDIO_SHOP
        if (shown_ || !url_.empty()) return true;
#endif
        return paste_;
    }
    void paste() { std::lock_guard<std::mutex> g(m_); paste_ = true; ring(); }
    /** O que veio: o texto colado, ou a chave da compra. false = nada de novo. */
    bool take(std::string* text) {
        std::lock_guard<std::mutex> g(m_);
        if (!fresh_) return false;
        fresh_ = false;
        *text = std::exchange(text_, {});
        return true;
    }
#if STUDIO_SHOP
    void open(const std::string& url) { std::lock_guard<std::mutex> g(m_); url_ = url; ring(); }
    /** Uma vez por volta, enquanto está aberta. */
    void tick(int64_t tMs) { std::lock_guard<std::mutex> g(m_); if (shown_ && tMs - asked_ >= 250) { asked_ = tMs; ring(); } }
#endif

private:
    void ring() { const uint64_t one = 1; if (fd_ >= 0) (void)!write(fd_, &one, sizeof one); }
    static int called(int fd, int, void* data) {
        uint64_t n;
        (void)!read(fd, &n, sizeof n);
        static_cast<Window*>(data)->serve();
        return 1;
    }

    // ---------- fio da interface ----------

    static std::string words(java::Java& j, jobject text) {
        std::string out;
        jstring s = static_cast<jstring>(j.get(text, "toString", "()Ljava/lang/String;"));
        if (!s) return out;
        if (const char* p = j.e->GetStringUTFChars(s, nullptr)) { out = p; j.e->ReleaseStringUTFChars(s, p); }
        return out;
    }
    void serve() {
        std::lock_guard<std::mutex> g(m_);
        if (fd_ < 0) return;
        JNIEnv* e = activity_->env;
        java::Frame frame(e, 64);
        if (!frame.ok) return;
        if (std::exchange(paste_, false)) {
            java::Java j{e};
            jobject board = j.get(activity_->clazz, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", e->NewStringUTF("clipboard"));
            jobject clip = j.get(board, "getPrimaryClip", "()Landroid/content/ClipData;");
            std::string t;
            if (clip && j.num(clip, "getItemCount", "()I") > 0) {
                jobject item = j.get(clip, "getItemAt", "(I)Landroid/content/ClipData$Item;", jint(0));
                t = words(j, j.get(item, "coerceToText", "(Landroid/content/Context;)Ljava/lang/CharSequence;", activity_->clazz));
            }
            give(std::move(t));
        }
#if STUDIO_SHOP
        if (!url_.empty()) { const std::string url = std::exchange(url_, {}); if (!shown_) show(e, url); }
        else if (shown_) look(e);
#endif
    }
    void give(std::string t) { text_ = std::move(t); fresh_ = true; ALooper_wake(app_); }

#if STUDIO_SHOP
    void show(JNIEnv* e, const std::string& url) {
        java::Java j{e};
        jobject me = activity_->clazz;
        jobject dialog = j.make(j.cls("android/app/Dialog"), "(Landroid/content/Context;I)V", me, jint(0x0103000D));  // Theme.Light.NoTitleBar
        jobject page = j.make(j.cls("android/widget/LinearLayout"), "(Landroid/content/Context;)V", me), bar = j.make(j.cls("android/widget/LinearLayout"), "(Landroid/content/Context;)V", me);
        j.run(page, "setOrientation", "(I)V", jint(1));
        j.run(page, "setFitsSystemWindows", "(Z)V", jboolean(1));
        j.run(page, "setBackgroundColor", "(I)V", jint(-1));
        j.run(bar, "setGravity", "(I)V", jint(16));
        // um botão de duas posições: sem código Java não se ouve um toque, mas vê-se que mudou
        jobject shut = j.make(j.cls("android/widget/ToggleButton"), "(Landroid/content/Context;)V", me);
        jstring close = e->NewStringUTF(tr("Fechar"));
        for (const char* what : {"setTextOn", "setTextOff"}) j.run(shut, what, "(Ljava/lang/CharSequence;)V", close);
        j.run(shut, "setChecked", "(Z)V", jboolean(0));
        jobject where = j.make(j.cls("android/widget/TextView"), "(Landroid/content/Context;)V", me);
        j.run(where, "setTextColor", "(I)V", jint(0xFF444A52));
        j.run(where, "setPadding", "(IIII)V", jint(24), jint(0), jint(24), jint(0));
        jobject web = j.make(j.cls("android/webkit/WebView"), "(Landroid/content/Context;)V", me);
        jobject set = j.get(web, "getSettings", "()Landroid/webkit/WebSettings;");
        j.run(set, "setJavaScriptEnabled", "(Z)V", jboolean(1));
        j.run(set, "setDomStorageEnabled", "(Z)V", jboolean(1));
        j.run(set, "setAllowFileAccess", "(Z)V", jboolean(0));
        j.run(set, "setAllowContentAccess", "(Z)V", jboolean(0));
        j.run(web, "setWebViewClient", "(Landroid/webkit/WebViewClient;)V", j.make(j.cls("android/webkit/WebViewClient"), "()V"));  // sem ele as ligações abrem noutra app
        if (jclass c = j.cls("android/webkit/CookieManager")) {  // a página do cartão vem de outro sítio
            jmethodID m = e->GetStaticMethodID(c, "getInstance", "()Landroid/webkit/CookieManager;");
            jobject jar = j.good() ? e->CallStaticObjectMethod(c, m) : nullptr;
            if (j.good()) j.run(jar, "setAcceptThirdPartyCookies", "(Landroid/webkit/WebView;Z)V", web, jboolean(1));
        }
        jclass room = j.cls("android/widget/LinearLayout$LayoutParams");
        const char* add = "(Landroid/view/View;Landroid/view/ViewGroup$LayoutParams;)V";
        j.run(bar, "addView", "(Landroid/view/View;)V", shut);
        j.run(bar, "addView", "(Landroid/view/View;)V", where);
        j.run(page, "addView", add, bar, j.make(room, "(II)V", jint(-1), jint(-2)));
        j.run(page, "addView", add, web, j.make(room, "(IIF)V", jint(-1), jint(0), jfloat(1)));
        j.run(dialog, "setContentView", "(Landroid/view/View;)V", page);
        j.run(j.get(dialog, "getWindow", "()Landroid/view/Window;"), "setSoftInputMode", "(I)V", jint(0x10));  // a página encolhe com o teclado
        j.run(j.get(dialog, "getWindow", "()Landroid/view/Window;"), "setLayout", "(II)V", jint(-1), jint(-1));
        j.run(web, "loadUrl", "(Ljava/lang/String;)V", e->NewStringUTF(url.c_str()));
        j.run(dialog, "show", "()V");
        if (!j.ok) { give({}); return; }
        dialog_ = e->NewGlobalRef(dialog); web_ = e->NewGlobalRef(web); shut_ = e->NewGlobalRef(shut); where_ = e->NewGlobalRef(where);
        shown_ = true;
        host_.clear();
        ALooper_wake(app_);
    }
    static std::string hostOf(const std::string& url) {
        if (url.compare(0, 8, "https://") != 0) return {};
        return url.substr(8, url.find_first_of("/?#:", 8) - 8);
    }
    static bool polar(const std::string& host) { return host == "polar.sh" || (host.size() > 9 && host.compare(host.size() - 9, 9, ".polar.sh") == 0); }
    void look(JNIEnv* e) {
        java::Java j{e};
        if (!j.yes(dialog_, "isShowing", "()Z") || j.yes(shut_, "isChecked", "()Z")) { leave(e, {}); return; }
        jobject at = j.get(web_, "getUrl", "()Ljava/lang/String;");
        const std::string host = at ? hostOf(words(j, at)) : std::string();
        if (host != host_) { host_ = host; j.run(where_, "setText", "(Ljava/lang/CharSequence;)V", e->NewStringUTF(host.c_str())); }
        if (!polar(host)) return;  // nas páginas do banco não se lê nada
        if (jobject name = j.get(web_, "getTitle", "()Ljava/lang/String;")) if (const std::string key = pro::keyIn(words(j, name)); !key.empty()) { leave(e, key); return; }
        j.run(web_, "evaluateJavascript", "(Ljava/lang/String;Landroid/webkit/ValueCallback;)V",
              e->NewStringUTF("(function(){var t=document.body?document.body.innerText:'';document.querySelectorAll('input').forEach(function(i){if(/^ASPRO-/i.test(i.value))t+=' '+i.value});"
                              "var m=t.match(/ASPRO-[0-9A-F]{8}(-[0-9A-F]{4}){3}-[0-9A-F]{12}/i);if(m)document.title=m[0]})()"),
              static_cast<jobject>(nullptr));
    }
    void leave(JNIEnv* e, const std::string& key) {
        java::Java j{e};
        j.run(dialog_, "dismiss", "()V");
        j.ok = true;
        j.run(web_, "destroy", "()V");
        forget(e);
        give(key);
    }
    void forget(JNIEnv* e) {
        for (jobject* o : {&dialog_, &web_, &shut_, &where_}) { if (*o) e->DeleteGlobalRef(*o); *o = nullptr; }
        shown_ = false;
    }
    jobject dialog_ = nullptr, web_ = nullptr, shut_ = nullptr, where_ = nullptr;
    std::string url_, host_;
    bool shown_ = false;
    int64_t asked_ = 0;
#endif
    ANativeActivity* activity_ = nullptr;
    ALooper* app_ = nullptr;
    int fd_ = -1;
    std::mutex m_;
    bool paste_ = false, fresh_ = false;
    std::string text_;
};

}  // namespace studio::shopfront
