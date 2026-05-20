# Guitar Hero — Standalone NAM + IR Host para Linux

Aplicación mínima de host de guitarra/bajo para Arch Linux.
Sin DAW, sin VST hosting general. Solo NAM + IR + baja latencia.

---

## Stack

| Capa | Librería | Razón |
|---|---|---|
| Lenguaje | **C++20** | NAM Core es C++; ecosistema de audio RT maduro |
| Audio backend | **JACK API** via `pipewire-jack` | Ya instalado; latencia mínima; sin daemon extra |
| Modelos NAM | **NeuralAmpModelerCore** (submodule) | Librería oficial del proyecto NAM |
| Carga de WAV | **libsndfile** | Ya instalado; estándar de facto |
| Convolución IR | **zita-convolver** | Partitioned convolution; en extra repo; usa FFTW3 |
| GUI | **Dear ImGui + GLFW3** | Header-mostly; sin framework pesado |
| Build | **CMake + git submodules** | Estándar; reproducible en Arch |

### Por qué JACK API y no ALSA/PortAudio
`pipewire-jack` ya está instalado y simula JACK transparentemente — no hace falta
daemon separado ni `jack2`. Latencia de 64–128 muestras alcanzable sin configuración extra.

### Por qué no Rust
NAM Core es C++; el binding FFI añade complejidad sin beneficio real.

---

## Cadena de señal

```
JACK input buffer
      │
      ▼
NAMProcessor::process()        ← NeuralAmpModelerCore inference
      │
      ▼
ConvolutionEngine::process()   ← zita-convolver (bypass si IR desactivado)
      │
      ▼
JACK output buffer
```

**Regla de oro del audio RT:** el hilo de JACK NUNCA hace malloc, new, I/O,
ni llama a mutex. Los modelos se cargan en un hilo worker y se intercambian
usando `std::atomic<T*>` con un patrón de double-buffer.

---

## Arquitectura de hilos

```
┌─────────────────────────────────────────────────────────┐
│                       GUI Thread                        │
│  Dear ImGui (GLFW3 + OpenGL3)                          │
│  - File picker para .nam y .wav (tinyfiledialogs.h)    │
│  - Toggle IR on/off                                    │
│  - Peak meters (lee atomics, no toca el audio thread)  │
└────────────────────┬────────────────────────────────────┘
                     │ std::atomic<> (lock-free)
┌────────────────────▼────────────────────────────────────┐
│               Audio Thread (JACK RT callback)           │
│  - Solo lectura de atomics, cero allocations            │
│  - peak_in / peak_out escritos con atomic store         │
└─────────────────────────────────────────────────────────┘
```

---

## Estructura de directorios

```
guitar-hero/
├── CMakeLists.txt
├── ARCHITECTURE.md             ← este archivo
├── deps/
│   ├── NeuralAmpModelerCore/   ← git submodule
│   └── imgui/                  ← git submodule
├── src/
│   ├── main.cpp                ← init JACK + GUI event loop
│   ├── audio/
│   │   ├── AudioEngine.hpp/cpp ← cliente JACK, callback, ports
│   │   ├── NAMProcessor.hpp/cpp← wrapper sobre NeuralAmpModelerCore
│   │   └── IREngine.hpp/cpp    ← libsndfile + zita-convolver
│   ├── ui/
│   │   └── MainWindow.hpp/cpp  ← toda la GUI con ImGui
│   └── app/
│       └── AppState.hpp        ← struct con atomics compartidos
└── .gitmodules
```

---

## CMakeLists.txt principal (esquema)

```cmake
cmake_minimum_required(VERSION 3.20)
project(guitar-hero CXX)
set(CMAKE_CXX_STANDARD 20)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JACK    REQUIRED jack)
pkg_check_modules(SNDFILE REQUIRED sndfile)
pkg_check_modules(ZITA    REQUIRED zita-convolver)
find_package(OpenGL REQUIRED)

add_subdirectory(deps/NeuralAmpModelerCore)

# ImGui compilado directamente como target
add_library(imgui STATIC
    deps/imgui/imgui.cpp
    deps/imgui/imgui_draw.cpp
    deps/imgui/imgui_tables.cpp
    deps/imgui/imgui_widgets.cpp
    deps/imgui/backends/imgui_impl_glfw.cpp
    deps/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC deps/imgui deps/imgui/backends)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

add_executable(guitar-hero
    src/main.cpp
    src/audio/AudioEngine.cpp
    src/audio/NAMProcessor.cpp
    src/audio/IREngine.cpp
    src/ui/MainWindow.cpp)
target_link_libraries(guitar-hero PRIVATE
    NAM imgui
    ${JACK_LIBRARIES} ${SNDFILE_LIBRARIES} ${ZITA_LIBRARIES})
target_include_directories(guitar-hero PRIVATE src)
```

---

## AppState compartido

```cpp
// src/app/AppState.hpp
struct AppState {
    // El audio thread lee estos con acquire; GUI escribe con release
    std::atomic<nam::AbstractModel*> current_model{nullptr};
    std::atomic<bool>  ir_enabled{true};
    // El audio thread escribe; GUI lee para los vu-meters
    std::atomic<float> peak_in{0.f};
    std::atomic<float> peak_out{0.f};
};
```

---

## JACK callback (esquema)

```cpp
// AudioEngine.cpp
static int process_callback(jack_nframes_t nframes, void* arg) {
    auto* e = static_cast<AudioEngine*>(arg);
    float* in  = (float*)jack_port_get_buffer(e->port_in,  nframes);
    float* out = (float*)jack_port_get_buffer(e->port_out, nframes);

    // 1. Copiar input a buffer de trabajo (evitar aliasing)
    std::copy(in, in + nframes, e->work_buf.data());

    // 2. NAM — swap atómico, sin lock
    if (auto* model = e->state.current_model.load(std::memory_order_acquire))
        model->process(e->work_buf.data(), nframes);

    // 3. IR convolution
    if (e->state.ir_enabled.load(std::memory_order_relaxed))
        e->ir_engine.process(e->work_buf.data(), out, nframes);
    else
        std::copy(e->work_buf.begin(), e->work_buf.end(), out);

    // 4. Peak meters (sin lock, no importa si hay tear ocasional)
    float peak = *std::max_element(in, in + nframes);
    e->state.peak_in.store(peak, std::memory_order_relaxed);

    return 0;
}
```

---

## zita-convolver setup

```cpp
// IREngine.cpp — inicialización al cargar un IR
bool IREngine::load(const std::string& path, int sample_rate, int buffer_size) {
    SF_INFO info{};
    SNDFILE* f = sf_open(path.c_str(), SFM_READ, &info);
    if (!f) return false;

    std::vector<float> ir(info.frames);
    sf_readf_float(f, ir.data(), info.frames);
    sf_close(f);

    // TODO: resample si info.samplerate != sample_rate

    convproc_ = std::make_unique<Convproc>();
    convproc_->configure(1, 1, ir.size(), buffer_size,
                         buffer_size, Convproc::MAXPART);
    convproc_->impdata_begin(0, 0, 1, ir.data(), 0, ir.size());
    convproc_->start_process(SCHED_FIFO, 70);
    return true;
}

void IREngine::process(const float* in, float* out, int n) {
    std::copy(in, in + n, convproc_->inpdata(0));
    convproc_->process(false);
    std::copy(convproc_->outdata(0), convproc_->outdata(0) + n, out);
}
```

---

## Fases del MVP

### Fase 1 — Passthrough JACK (1–2 h)
- Crear cliente JACK que copia input a output
- Probar con `jack_lsp` y `pw-top`
- Confirmar latencia con `jack_iodelay`

### Fase 2 — NAM en tiempo real (2–4 h)
- Añadir NeuralAmpModelerCore como submodule
- Cargar `.nam` desde argumento CLI
- Verificar con auriculares que el modelo suena

### Fase 3 — IR con zita-convolver (2–3 h)
- Instalar `zita-convolver fftw`
- Cargar `.wav` con libsndfile, pasar a `Convproc`
- Bypass toggle con `std::atomic<bool>`

### Fase 4 — GUI con ImGui (3–5 h)
- Ventana GLFW3 con Dear ImGui
- `tinyfiledialogs.h` para abrir archivos (header-only, sin deps)
- Toggle IR, peak meters con valores atómicos
- Hotload de modelo/IR sin cortar el audio

---

## Dependencias a instalar

```bash
# Ya instalados: pipewire-jack libsndfile cmake
sudo pacman -S glfw zita-convolver fftw

# Submodules (al hacer git init):
git submodule add https://github.com/sdatkinson/NeuralAmpModelerCore deps/NeuralAmpModelerCore
git submodule add https://github.com/ocornut/imgui deps/imgui
```

---

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/guitar-hero
```

---

## Problemas esperables y soluciones

| Problema | Causa | Solución |
|---|---|---|
| Xruns / glitches | Buffer demasiado pequeño | Aumentar a 128 o 256 frames; monitorear con `pw-top` |
| Sin permisos RT | Usuario fuera del grupo realtime | `sudo pacman -S realtime-privileges` + reiniciar sesión |
| Sample rate mismatch | Interfaz a 44.1kHz, modelo a 48kHz | Forzar 48kHz: `pw-metadata -n settings 0 clock.force-rate 48000` |
| IR en sample rate diferente | WAV a 44.1kHz con sistema a 48kHz | Usar IRs a 48kHz; futuro: añadir resample con `libsamplerate` |
| Feedback loop | Direct monitoring ON + soft monitoring ON | Desactivar direct monitoring en el Scarlett/MOTU M4 |
| NAM muy lento | Modelo Standard en CPU lenta | Usar modelo Nano; o aumentar buffer |
| Corte al cambiar modelo | Swap bloqueante | Cargar en hilo worker + `atomic::store` cuando listo |

---

## Extensibilidad futura (sin sobreingeniería ahora)

- **EQ pre/post:** añadir biquad IIR en el callback antes/después del NAM
- **Múltiples modelos en cadena:** `std::vector<NAMProcessor>` en AudioEngine
- **Preset system:** serializar rutas + parámetros a JSON (nlohmann/json ya es dep de NAM Core)
- **Stereo IR:** zita-convolver soporta N×M canales nativamente
- **PKGBUILD para Arch:** `makedepends=(glfw zita-convolver fftw base-devel)`, `depends=(pipewire-jack libsndfile zita-convolver)`
