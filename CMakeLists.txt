cmake_minimum_required(VERSION 3.20)
project(ampulse CXX C)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD   11)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JACK    REQUIRED jack)
pkg_check_modules(SNDFILE REQUIRED sndfile)
find_package(OpenGL REQUIRED)

find_library(ZITA_LIB zita-convolver REQUIRED)
find_path(ZITA_INCLUDE_DIR zita-convolver.h PATHS /usr/include REQUIRED)

# ── NeuralAmpModelerCore (no exporta target; lo compilamos aquí) ─────────────
set(NAM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/NeuralAmpModelerCore")
set(NAM_DEPS "${NAM_DIR}/Dependencies")

file(GLOB_RECURSE NAM_SOURCES
    "${NAM_DIR}/NAM/*.cpp"
    "${NAM_DIR}/NAM/*.c")

add_library(NAM STATIC ${NAM_SOURCES})

target_include_directories(NAM PUBLIC
    "${NAM_DIR}"               # para #include "NAM/dsp.h"
    "${NAM_DEPS}/eigen"
    "${NAM_DEPS}/nlohmann")

# Usar float en lugar de double como tipo de muestra NAM
target_compile_definitions(NAM PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
target_compile_options(NAM PRIVATE -O3 -ffast-math -Wno-error)
target_link_libraries(NAM PUBLIC stdc++fs)

# ── ImGui ────────────────────────────────────────────────────────────────────
add_library(imgui STATIC
    deps/imgui/imgui.cpp
    deps/imgui/imgui_draw.cpp
    deps/imgui/imgui_tables.cpp
    deps/imgui/imgui_widgets.cpp
    deps/imgui/backends/imgui_impl_glfw.cpp
    deps/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC
    deps/imgui
    deps/imgui/backends)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

# ── Ejecutable principal ──────────────────────────────────────────────────────
add_executable(ampulse
    src/main.cpp
    src/audio/AudioEngine.cpp
    src/audio/NAMProcessor.cpp
    src/audio/IREngine.cpp
    src/ui/MainWindow.cpp)

target_include_directories(ampulse PRIVATE src)

target_compile_definitions(ampulse PRIVATE NAM_SAMPLE_FLOAT)

target_link_libraries(ampulse PRIVATE
    # --whole-archive evita que el linker descarte los objetos de wavenet/lstm/etc.
    # que se registran via inicializadores estáticos en ConfigParserRegistry.
    "$<LINK_LIBRARY:WHOLE_ARCHIVE,NAM>"
    imgui
    ${JACK_LIBRARIES}
    ${SNDFILE_LIBRARIES}
    ${ZITA_LIB})

target_include_directories(ampulse PRIVATE
    ${JACK_INCLUDE_DIRS}
    ${SNDFILE_INCLUDE_DIRS}
    ${ZITA_INCLUDE_DIR})

target_compile_options(ampulse PRIVATE -O3 -ffast-math)
