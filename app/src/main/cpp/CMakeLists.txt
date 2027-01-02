cmake_minimum_required(VERSION 3.22.1)
project(animationstudio C CXX)

# A aplicação inteira é C++: uma biblioteca carregada pela NativeActivity do Android (sem Java nem Kotlin).
add_library(native_app_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
target_include_directories(native_app_glue PUBLIC ${ANDROID_NDK}/sources/android/native_app_glue)

add_library(animation_engine SHARED studio_android.cpp)
set_target_properties(animation_engine PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_include_directories(animation_engine PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# Sempre otimizado, também no APK de depuração: o desenho é feito no CPU.
target_compile_options(animation_engine PRIVATE -O2)
# Sem isto o ponto de entrada da NativeActivity é retirado pelo ligador.
target_link_options(animation_engine PRIVATE "-Wl,-u,ANativeActivity_onCreate" "-Wl,-u,studio_onCreate")  # num só pedaço: o CMake junta os "-u" repetidos

# O commit de que este APK foi feito, mostrado ao abrir a app (no CI vem em GITHUB_SHA).
set(STUDIO_BUILD "local")
if(DEFINED ENV{GITHUB_SHA})
    string(SUBSTRING "$ENV{GITHUB_SHA}" 0 7 STUDIO_BUILD)
endif()
target_compile_definitions(animation_engine PRIVATE "STUDIO_BUILD=\"${STUDIO_BUILD}\"")

# A nuvem só se liga com -Pnuvem=sim, depois de estar a funcionar no servidor verdadeiro; sem isso a app diz que ainda não está ligada.
if(STUDIO_NUVEM STREQUAL "sim")
    target_compile_definitions(animation_engine PRIVATE STUDIO_CLOUD=1)
endif()
# O Pro. STUDIO_LOJA=play: a versão para a Google Play, sem nada para comprar nem navegador. STUDIO_POLAR=producao: a loja a sério.
set(STUDIO_LOJA "propria" CACHE STRING "propria ou play")
set(STUDIO_POLAR "teste" CACHE STRING "teste ou producao")
if(STUDIO_LOJA STREQUAL "play")
    target_compile_definitions(animation_engine PRIVATE STUDIO_SHOP=0)
elseif(NOT STUDIO_LOJA STREQUAL "propria")
    message(FATAL_ERROR "STUDIO_LOJA: propria ou play")
endif()
if(STUDIO_POLAR STREQUAL "producao")
    # os planos e a organização estão no servidor (servidor/conta); a app só precisa da loja para ver se um pagamento já passou
    target_compile_definitions(animation_engine PRIVATE "STUDIO_PRO_API=\"https://api.polar.sh\"" STUDIO_STORE_TRIAL=0)
elseif(NOT STUDIO_POLAR STREQUAL "teste")
    message(FATAL_ERROR "STUDIO_POLAR: teste ou producao")
endif()

# O ID do cliente Web do Google (não é segredo) já vem em studio_googlesheet.hpp; -DSTUDIO_GOOGLE_CLIENT=… troca-o.
set(STUDIO_GOOGLE_CLIENT "" CACHE STRING "ID do cliente Web do Google")
if(NOT STUDIO_GOOGLE_CLIENT STREQUAL "")
    target_compile_definitions(animation_engine PRIVATE "STUDIO_GOOGLE_CLIENT=\"${STUDIO_GOOGLE_CLIENT}\"")
endif()

find_library(log-lib log)
target_link_libraries(animation_engine native_app_glue ${log-lib} android jnigraphics mediandk aaudio EGL GLESv3)
