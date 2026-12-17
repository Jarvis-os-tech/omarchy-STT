# Whistle Dictate (Omarchy Local STT)

Local, low-latency C++20 voice dictation daemon for Omarchy / Hyprland powered by Cactus Whistle.

## Features
- **Persistent C++20 daemon** (`whistle-dictate daemon`): loads `libcactus.so` and `whistle.cact` once in memory over a Unix socket (`$XDG_RUNTIME_DIR/whistle-dictate/daemon.sock`) with `flock` locking.
- **Direct PipeWire/PulseAudio capture**: streams 16 kHz mono `float32` audio via `libpulse-simple` directly to `cactus_transcribe` (no temp WAV files or Python startup overhead).
- **Superwhisper-style glowing border overlay**: fullscreen, click-through `gtk4-layer-shell` overlay with inward-fading crimson/coral glow while listening and amber/gold while transcribing.
- **Controls while active**:
  - `Super+H` (or `Alt+Space` via `omarchy-dictation`): toggle recording
  - `Enter`: stop, transcribe, and type into the focused window
  - `Escape`: cancel and discard the current recording
- **Wayland text injection**: `wtype --` for short text and `wl-copy` + `Ctrl+V` above `type_threshold`.

## Build & Install

```bash
./install.sh
```

## Tests

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/whistle_tests
```

## Configuration

`~/.config/whistle-dictate/config.ini` is auto-created on first run.
