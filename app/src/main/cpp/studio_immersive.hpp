// A barra de baixo do Android (e a de cima) escondida no app todo (pedido do dono em 01/01/2027: atrapalha a animar e fazia sair sem querer).
// Fica o modo imersivo "transitório": só aparece puxando da beira do ecrã, por cima do app, e some sozinha; o primeiro deslize só a mostra.
// Volta a esconder-se sempre que a janela recupera o foco (depois do teclado, da galeria, da folha do Google ou do navegador) e quando muda o
// tamanho. Android 11 ou mais: WindowInsetsController; 9 e 10: as bandeiras antigas do decorView. Tudo no fio da interface, por JNI.
// Android 10 ou mais com gestos: o meio das duas beiras (200 dp, o máximo que o Android deixa) fica para a app, para um traço que começa na beira
// não voltar para trás. O recorte da câmara não se usa (o modo do manifesto fica o de origem), por isso nenhum botão fica lá por baixo. Sem teste no computador.
#pragma once
#include <android/looper.h>
#include <android/native_activity.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>

#include "studio_java.hpp"

namespace studio::immersive {

class Bars {
public:
    void start(ANativeActivity* activity, float density) {
        density_ = density;
        ALooper* looper = java::mainLooper();
        if (!looper || fd_ >= 0) return;
        activity_ = activity;
        fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (fd_ >= 0 && ALooper_addFd(looper, fd_, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, &Bars::called, this) == 1) { hide(); return; }
        if (fd_ >= 0) close(fd_);
        fd_ = -1;
    }
    void stop() {
        if (fd_ < 0) return;
        ALooper_removeFd(java::mainLooper(), fd_);
        close(fd_);
        fd_ = -1;
    }
    /** Pede ao fio da interface que esconda as barras (pode chamar-se de qualquer fio, as vezes que for preciso). */
    void hide() { if (fd_ >= 0) { const uint64_t one = 1; [[maybe_unused]] const ssize_t n = write(fd_, &one, sizeof one); } }

private:
    static int called(int fd, int, void* data) {
        uint64_t n = 0;
        [[maybe_unused]] const ssize_t r = read(fd, &n, sizeof n);
        static_cast<Bars*>(data)->apply();
        return 1;
    }
    void apply() const {
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return;
        java::Java j{e};
        jobject window = j.get(activity_->clazz, "getWindow", "()Landroid/view/Window;");
        if (!window) return;
        if (activity_->sdkVersion >= 30) {
            jobject controller = j.get(window, "getInsetsController", "()Landroid/view/WindowInsetsController;");
            if (!controller) return;
            constexpr jint kStatus = 1, kNavigation = 2;  // WindowInsets.Type.statusBars(), navigationBars()
            constexpr jint kBySwipe = 2;                   // BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            j.run(controller, "setSystemBarsBehavior", "(I)V", kBySwipe);
            j.run(controller, "hide", "(I)V", kStatus | kNavigation);
        }
        jobject decor = j.get(window, "getDecorView", "()Landroid/view/View;");
        if (!decor) return;
        if (activity_->sdkVersion >= 29) keepEdges(e, decor);
        if (activity_->sdkVersion >= 30) return;
        // IMMERSIVE_STICKY | FULLSCREEN | HIDE_NAVIGATION | LAYOUT_FULLSCREEN | LAYOUT_HIDE_NAVIGATION | LAYOUT_STABLE
        constexpr jint kFlags = 0x1000 | 0x4 | 0x2 | 0x400 | 0x200 | 0x100;
        j.run(decor, "setSystemUiVisibility", "(I)V", kFlags);
    }

    /** As duas beiras, ao meio da altura, ficam para a app (o resto continua a ser do gesto de voltar). */
    void keepEdges(JNIEnv* e, jobject decor) const {
        java::Java j{e};
        const int w = j.num(decor, "getWidth", "()I"), h = j.num(decor, "getHeight", "()I");
        if (w <= 0 || h <= 0) return;
        const int side = static_cast<int>(std::lround(32.f * density_)), tall = static_cast<int>(std::lround(200.f * density_));
        const int top = std::max(0, h / 2 - tall / 2), bottom = std::min(h, top + tall);
        jclass rect = j.cls("android/graphics/Rect"), list = j.cls("java/util/ArrayList");
        jobject rects = j.make(list, "()V");
        jobject left = j.make(rect, "(IIII)V", jint(0), jint(top), jint(side), jint(bottom));
        jobject right = j.make(rect, "(IIII)V", jint(w - side), jint(top), jint(w), jint(bottom));
        if (!j.ok) return;
        j.yes(rects, "add", "(Ljava/lang/Object;)Z", left);
        j.yes(rects, "add", "(Ljava/lang/Object;)Z", right);
        j.run(decor, "setSystemGestureExclusionRects", "(Ljava/util/List;)V", rects);
    }

    float density_ = 2.5f;
    ANativeActivity* activity_ = nullptr;
    int fd_ = -1;
};

}  // namespace studio::immersive
