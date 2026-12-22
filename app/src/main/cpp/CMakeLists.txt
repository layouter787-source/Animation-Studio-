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
target_link_options(animation_engine PRIVATE "-u" "ANativeActivity_onCreate")

find_library(log-lib log)
target_link_libraries(animation_engine native_app_glue ${log-lib} android)
