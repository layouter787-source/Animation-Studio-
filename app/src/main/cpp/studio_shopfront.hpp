// Colar da área de transferência, e o navegador embutido onde se paga. Tudo em C++, por JNI, no fio da interface (como em studio_keyboard.hpp).
// A janela da app é toda nossa e o Android não desenha lá nada dele: a página vai numa janela só dela (um Dialog com um WebView), posta exatamente no
// retângulo que studio_counter.hpp lhe dá, por baixo da barra que a app desenha. Os toques fora dela chegam à app. Sem código Java não se recebem avisos
// do navegador: pergunta-se-lhe, enquanto está aberto, como está.
// Na versão para a Google Play (STUDIO_SHOP 0) só existe o colar.
#pragma once
#include <android/looper.h>
#include <android/native_activity.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>

#include "studio_counter.hpp"
#include "studio_java.hpp"

namespace studio::shopfront {

class Window : public counter::Browser {
public:
    using Box = ui::Box;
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
    void paste() { std::lock_guard<std::mutex> g(m_); paste_ = true; ring(); }
    /** O texto colado. false = nada de novo. */
    bool take(std::string* text) {
        std::lock_guard<std::mutex> g(m_);
        if (!fresh_) return false;
        fresh_ = false;
        *text = std::exchange(text_, {});
        return true;
    }

#if STUDIO_SHOP
    void open(const std::string& url, const Box& at, uint32_t back, bool upright) override {
        std::lock_guard<std::mutex> g(m_);
        url_ = url; at_ = at; ground_ = back; upright_ = upright;
        shut_ = back_ = again_ = false;
        view_ = {};
        view_.on = true;
        view_.url = url;
        ring();
    }
    void place(const Box& at) override { std::lock_guard<std::mutex> g(m_); at_ = at; if (view_.on) ring(); }
    void shut() override { std::lock_guard<std::mutex> g(m_); url_.clear(); view_ = {}; shut_ = true; ring(); }
    void back() override { std::lock_guard<std::mutex> g(m_); back_ = true; ring(); }
    void reload() override { std::lock_guard<std::mutex> g(m_); again_ = true; ring(); }
    View look() override { std::lock_guard<std::mutex> g(m_); return view_; }
    /** Uma vez por volta, enquanto está aberto. */
    void tick(int64_t tMs) { std::lock_guard<std::mutex> g(m_); if (view_.on && tMs - asked_ >= 100) { asked_ = tMs; ring(); } }
#else
    void open(const std::string&, const Box&, uint32_t, bool) override {}
    void place(const Box&) override {}
    void shut() override {}
    void back() override {}
    void reload() override {}
    View look() override { return {}; }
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
        if (!text) return out;
        jstring s = static_cast<jstring>(j.get(text, "toString", "()Ljava/lang/String;"));
        if (!s) return out;
        if (const char* p = j.e->GetStringUTFChars(s, nullptr)) { out = p; j.e->ReleaseStringUTFChars(s, p); }
        return out;
    }
    void serve() {
        std::lock_guard<std::mutex> g(m_);
        if (fd_ < 0) return;
        JNIEnv* e = activity_->env;
        java::Frame frame(e, 96);
        if (!frame.ok) return;
        if (std::exchange(paste_, false)) {
            java::Java j{e};
            jobject board = j.get(activity_->clazz, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", e->NewStringUTF("clipboard"));
            jobject clip = j.get(board, "getPrimaryClip", "()Landroid/content/ClipData;");
            text_.clear();
            if (clip && j.num(clip, "getItemCount", "()I") > 0) {
                jobject item = j.get(clip, "getItemAt", "(I)Landroid/content/ClipData$Item;", jint(0));
                text_ = words(j, j.get(item, "coerceToText", "(Landroid/content/Context;)Ljava/lang/CharSequence;", activity_->clazz));
            }
            fresh_ = true;
            ALooper_wake(app_);
        }
#if STUDIO_SHOP
        const View was = view_;
        if (std::exchange(shut_, false)) close(e);
        if (!url_.empty()) {
            const std::string url = std::exchange(url_, {});
            if (dialog_) close(e);
            if (!show(e, url)) { close(e); view_ = {}; }
        } else if (dialog_) look(e);
        if (was.on != view_.on || was.ready != view_.ready || was.behind != view_.behind || was.load != view_.load || was.url != view_.url || was.text != view_.text) ALooper_wake(app_);
#endif
    }

#if STUDIO_SHOP
    static void put(java::Java& j, jobject o, const char* name, int v) {
        jfieldID f = j.ok && o ? j.e->GetFieldID(j.e->GetObjectClass(o), name, "I") : nullptr;
        if (j.good() && f) j.e->SetIntField(o, f, v);
    }
    static int field(java::Java& j, jobject o, const char* name) {
        jfieldID f = j.ok && o ? j.e->GetFieldID(j.e->GetObjectClass(o), name, "I") : nullptr;
        return j.good() && f ? j.e->GetIntField(o, f) : 0;
    }
    /** Onde está uma janela no ecrã. */
    static std::pair<int, int> spot(java::Java& j, jobject view) {
        jintArray a = j.e->NewIntArray(2);
        j.run(view, "getLocationOnScreen", "([I)V", a);
        jint v[2] = {0, 0};
        if (j.ok && a) j.e->GetIntArrayRegion(a, 0, 2, v);
        return {v[0], v[1]};
    }
    /** Quanto o teclado tapa da janela. */
    int covered(java::Java& j, jobject view) const {
        if (activity_->sdkVersion < 30) return 0;  // antes disso é o próprio Android que encolhe a janela
        jobject in = j.get(view, "getRootWindowInsets", "()Landroid/view/WindowInsets;");
        jobject b = in ? j.get(in, "getInsets", "(I)Landroid/graphics/Insets;", jint(8)) : nullptr;  // WindowInsets.Type.ime()
        const int n = b ? field(j, b, "bottom") : 0;
        j.ok = true;
        return n;
    }
    bool show(JNIEnv* e, const std::string& url) {
        java::Java j{e};
        jobject me = activity_->clazz;
        if (upright_) j.run(me, "setRequestedOrientation", "(I)V", jint(7));  // ao alto, para qualquer dos lados
        j.ok = true;
        turned_ = upright_;
        const int look = field(j, j.get(me, "getApplicationInfo", "()Landroid/content/pm/ApplicationInfo;"), "theme");  // o mesmo tema da app
        jobject dialog = j.make(j.cls("android/app/Dialog"), "(Landroid/content/Context;I)V", me, jint(look));
        jobject page = j.make(j.cls("android/widget/FrameLayout"), "(Landroid/content/Context;)V", me);
        j.run(page, "setBackgroundColor", "(I)V", jint(ground_));
        jobject web = j.make(j.cls("android/webkit/WebView"), "(Landroid/content/Context;)V", me);
        j.run(web, "setBackgroundColor", "(I)V", jint(ground_));
        jobject set = j.get(web, "getSettings", "()Landroid/webkit/WebSettings;");
        for (const char* yes : {"setJavaScriptEnabled", "setDomStorageEnabled", "setUseWideViewPort", "setLoadWithOverviewMode"}) j.run(set, yes, "(Z)V", jboolean(1));
        for (const char* no : {"setAllowFileAccess", "setAllowContentAccess", "setSaveFormData", "setGeolocationEnabled"}) j.run(set, no, "(Z)V", jboolean(0));
        j.run(web, "setWebViewClient", "(Landroid/webkit/WebViewClient;)V", j.make(j.cls("android/webkit/WebViewClient"), "()V"));  // sem ele as ligações abrem noutra app
        if (jclass c = j.cls("android/webkit/CookieManager")) {  // o campo do cartão e a confirmação do banco vêm de outros sítios
            jmethodID m = e->GetStaticMethodID(c, "getInstance", "()Landroid/webkit/CookieManager;");
            jobject jar = j.good() ? e->CallStaticObjectMethod(c, m) : nullptr;
            if (j.good()) j.run(jar, "setAcceptThirdPartyCookies", "(Landroid/webkit/WebView;Z)V", web, jboolean(1));
        }
        j.run(page, "addView", "(Landroid/view/View;)V", web);
        j.run(dialog, "setContentView", "(Landroid/view/View;)V", page);
        jobject window = j.get(dialog, "getWindow", "()Landroid/view/Window;");
        // NOT_TOUCH_MODAL: o que se toca fora dela é da app. LAYOUT_IN_SCREEN, HARDWARE_ACCELERATED
        j.run(window, "addFlags", "(I)V", jint(0x20 | 0x100 | 0x1000000));
        j.run(window, "clearFlags", "(I)V", jint(0x2));  // não escurece o resto
        j.run(window, "setGravity", "(I)V", jint(0x33));  // contado do canto de cima, à esquerda
        j.run(window, "setSoftInputMode", "(I)V", jint(activity_->sdkVersion < 30 ? 0x10 : 0x30));
        j.run(window, "setWindowAnimations", "(I)V", jint(0));
        if (!j.ok) return false;
        dialog_ = e->NewGlobalRef(dialog); web_ = e->NewGlobalRef(web); page_ = e->NewGlobalRef(page);
        x_ = static_cast<int>(at_.x); y_ = static_cast<int>(at_.y);
        put_ = Box{-1, -1, -1, -1};
        keys_ = 0;
        alpha_ = -1;
        fit(j, false);
        j.run(web, "loadUrl", "(Ljava/lang/String;)V", e->NewStringUTF(url.c_str()));
        j.run(dialog, "show", "()V");
        return j.ok;
    }
    /** Põe a janela no sítio, e só a deixa ver quando já tem a página. Se o ecrã tem barras ou um recorte, acerta-se pelo que se mede. */
    void fit(java::Java& j, bool seen) {
        jobject window = j.get(dialog_, "getWindow", "()Landroid/view/Window;");
        bool change = false;
        if (!(put_.x == at_.x && put_.y == at_.y && put_.w == at_.w && put_.h == at_.h)) { put_ = at_; change = true; tries_ = 0; x_ = static_cast<int>(at_.x); y_ = static_cast<int>(at_.y); }
        else if (seen && tries_ < 12) {
            ++tries_;
            const auto ours = spot(j, j.get(j.get(activity_->clazz, "getWindow", "()Landroid/view/Window;"), "getDecorView", "()Landroid/view/View;"));
            const auto its = spot(j, page_);
            const int dx = ours.first + static_cast<int>(at_.x) - its.first, dy = ours.second + static_cast<int>(at_.y) - its.second;
            if (j.ok && (dx || dy) && std::abs(dx) < 400 && std::abs(dy) < 400) { x_ += dx; y_ += dy; change = true; }
        }
        const int alpha = view_.ready ? 1 : 0;
        if (!change && alpha == alpha_) return;
        alpha_ = alpha;
        jobject lp = j.get(window, "getAttributes", "()Landroid/view/WindowManager$LayoutParams;");
        put(j, lp, "x", x_); put(j, lp, "y", y_);
        put(j, lp, "width", static_cast<int>(at_.w)); put(j, lp, "height", static_cast<int>(at_.h));
        jfieldID f = j.ok ? j.e->GetFieldID(j.e->GetObjectClass(lp), "alpha", "F") : nullptr;
        if (j.good() && f) j.e->SetFloatField(lp, f, static_cast<jfloat>(alpha));
        j.run(window, "setAttributes", "(Landroid/view/WindowManager$LayoutParams;)V", lp);
    }
    void look(JNIEnv* e) {
        java::Java j{e};
        if (!j.yes(dialog_, "isShowing", "()Z")) {  // o botão de voltar do telemóvel fecha-a: se há uma página atrás, é para lá que se vai
            if (!j.yes(web_, "canGoBack", "()Z")) { close(e); view_ = {}; return; }
            j.run(dialog_, "show", "()V");
            back_ = true;
        }
        if (std::exchange(back_, false) && j.yes(web_, "canGoBack", "()Z")) j.run(web_, "goBack", "()V");
        if (std::exchange(again_, false)) j.run(web_, "reload", "()V");
        view_.load = j.num(web_, "getProgress", "()I");
        view_.behind = j.yes(web_, "canGoBack", "()Z");
        jobject at = j.get(web_, "getUrl", "()Ljava/lang/String;");
        if (at) view_.url = words(j, at);
        if (view_.load >= 90) view_.ready = true;
        fit(j, true);
        if (const int keys = covered(j, page_); keys != keys_) {  // com o teclado aberto a página encolhe, e o campo continua à vista
            keys_ = keys;
            j.run(page_, "setPadding", "(IIII)V", jint(0), jint(0), jint(0), jint(keys));
            if (keys) script(j, "setTimeout(function(){var a=document.activeElement;if(a)a.scrollIntoView({block:'center'})},120)");
        }
        view_.text.clear();
        if (!pro::ours(pro::hostOf(view_.url))) return;  // nas páginas do banco e do cartão não se lê nada
        view_.text = pro::keyIn(words(j, j.get(web_, "getTitle", "()Ljava/lang/String;")));
        if (view_.load == 100 && ++beat_ % 5 == 0)
            script(j, "(function(){var t=document.body?document.body.innerText:'';document.querySelectorAll('input').forEach(function(i){if(/^ASPRO-/i.test(i.value))t+=' '+i.value});"
                      "var m=t.match(/ASPRO-[0-9A-F]{8}(-[0-9A-F]{4}){3}-[0-9A-F]{12}/i);if(m&&document.title!==m[0])document.title=m[0]})()");
    }
    void script(java::Java& j, const char* what) {
        j.run(web_, "evaluateJavascript", "(Ljava/lang/String;Landroid/webkit/ValueCallback;)V", j.e->NewStringUTF(what), static_cast<jobject>(nullptr));
    }
    void close(JNIEnv* e) {
        java::Java j{e};
        if (dialog_) j.run(dialog_, "dismiss", "()V");
        j.ok = true;
        if (page_) j.run(page_, "removeAllViews", "()V");
        j.ok = true;
        if (web_) j.run(web_, "destroy", "()V");
        j.ok = true;
        forget(e);
        if (std::exchange(turned_, false)) j.run(activity_->clazz, "setRequestedOrientation", "(I)V", jint(6));  // de lado, como o resto da app
    }
    static void close(int fd) { ::close(fd); }
    void forget(JNIEnv* e) { for (jobject* o : {&dialog_, &web_, &page_}) { if (*o) e->DeleteGlobalRef(*o); *o = nullptr; } }

    jobject dialog_ = nullptr, web_ = nullptr, page_ = nullptr;
    std::string url_;
    Box at_, put_;
    uint32_t ground_ = 0;
    View view_;
    bool upright_ = false, turned_ = false, shut_ = false, back_ = false, again_ = false;
    int x_ = 0, y_ = 0, tries_ = 0, keys_ = 0, alpha_ = -1, beat_ = 0;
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
