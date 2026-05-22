# Ampulse

A standalone, DAW-free guitar and bass amp simulator for Linux.  
Runs [Neural Amp Models](https://www.neuralampmodeler.com/) (.nam) through Impulse Responses (.wav) in real time via JACK/PipeWire, with ultra-low latency.

![Ampulse screenshot placeholder](docs/screenshot.png)

---

## Features

- Real-time NAM inference (Standard, Lite, Nano models)
- Partitioned IR convolution via zita-convolver
- Hot-swap models and IRs without audio interruption
- Input/output gain in dB
- Bypass toggle
- Input and output peak meters
- Persistent config (`~/.config/ampulse/config.json`)
- Minimal ImGui UI — no DAW, no plugins, no dependencies beyond system libs

---

## Requirements

### Runtime

| Package | Purpose |
|---|---|
| `pipewire-jack` | JACK-compatible low-latency audio (no separate JACK daemon needed) |
| `libsndfile` | WAV file loading for IRs |
| `zita-convolver` | Partitioned FFT convolution |
| `fftw` | Required by zita-convolver |
| `glfw` | OpenGL window/input |
| OpenGL 3.3+ | GPU driver |

### Build

| Tool | Version |
|---|---|
| CMake | 3.20+ |
| GCC or Clang | C++20 support |
| pkg-config | Library detection |

Install on Arch Linux:

```bash
sudo pacman -S cmake base-devel pipewire-jack libsndfile zita-convolver fftw glfw
```

---

## Build

```bash
git clone --recurse-submodules https://github.com/fresquer/ampulse.git
cd ampulse

cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

The binary is `build/ampulse`.

---

## Usage

1. Start PipeWire (usually running already on modern Linux desktops).
2. Run Ampulse:
   ```bash
   ./build/ampulse
   ```
3. Connect the JACK ports using `qpwgraph`, `pw-jack`, or `carla`:
   - **Input:** your audio interface capture port → `ampulse:in`
   - **Output:** `ampulse:out` → your audio interface playback port
4. Load a `.nam` model and a `.wav` IR from the UI.

### Real-time privileges (recommended)

To get the lowest possible latency, add yourself to the `realtime` group:

```bash
sudo pacman -S realtime-privileges
sudo usermod -aG realtime $USER
# log out and back in
```

### Forcing 48 kHz (common fix for sample rate mismatch)

```bash
pw-metadata -n settings 0 clock.force-rate 48000
```

---

## Signal chain

```
JACK input
    │
    ▼
NAM inference       ← NeuralAmpModelerCore
    │
    ▼
IR convolution      ← zita-convolver (bypassable)
    │
    ▼
JACK output
```

All processing runs in the JACK real-time callback. Models are loaded on a background thread and hot-swapped atomically — zero glitches on model change.

---

## NAM models and IRs

- NAM models: [ToneHunt](https://tonehunt.org), [NAM Community](https://www.neuralampmodeler.com/)
- Impulse Responses: any mono/stereo `.wav` file. 48 kHz recommended.

---

## Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| Xruns / glitches | Buffer too small | Increase to 128 or 256 frames; monitor with `pw-top` |
| No RT permissions | User not in `realtime` group | `sudo pacman -S realtime-privileges` + re-login |
| Sample rate mismatch | Interface at 44.1 kHz | Force 48 kHz: `pw-metadata -n settings 0 clock.force-rate 48000` |
| IR sounds wrong | WAV at different sample rate | Use IRs at 48 kHz |
| Feedback loop | Direct monitoring ON + soft monitoring ON | Disable direct monitoring on your audio interface |
| NAM very slow | Standard model on slow CPU | Use Nano model, or increase buffer size |

---

## Architecture

See [ARCHITECTURE.md](ARCHITECTURE.md) for thread model, signal chain details, and design decisions.

---

## License

MIT — see [LICENSE](LICENSE).
