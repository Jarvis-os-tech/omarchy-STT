# Whistle Dictate — Local Voice Dictation for Hyprland/Wayland

A lightweight, **zero-GPU**, **zero-cloud** push-to-talk voice-to-text dictation utility for Arch/Omarchy Linux running Wayland + Hyprland.

Powered by **Cactus Compute's Whistle** (16.9 MB CPU-only STT model) — runs entirely locally on your CPU with minimal RAM overhead.

## Features

- **Pure Local Processing**: No API keys, no network calls, no cloud dependencies. Your voice never leaves your machine.
- **Tiny Footprint**: ~17 MB model, runs on CPU (tested on 12th Gen Intel i5, 8 GB RAM).
- **Toggle Hotkey**: Press `SUPER + H` to start recording, press again to stop and transcribe.
- **Smart Text Injection**: 
  - Short text (< 150 chars): direct `wtype` keystrokes for native terminal/editor compatibility
  - Long text (≥ 150 chars): clipboard + `Ctrl+V` for instant paragraph insertion
- **Keyword Biasing**: Pre-configured with developer terms (Hyprland, Quickshell, Omarchy, Wayland, GitHub, API, Python, TypeScript, etc.)
- **Waybar/Quickshell Integration**: State file at `$XDG_RUNTIME_DIR/whistle-dictate/whistle_state` (`listening`/`transcribing`/`idle`)
- **Safety Timeout**: Auto-stops after 30 seconds to prevent accidental long recordings
- **Stale PID Handling**: Gracefully recovers from crashed/leftover processes
- **Omarchy backend**: Installs `omarchy-dictation-whistle`, selects Whistle as the system dictation backend, and disables Superwhisper shortcuts/service.
- **Floating popup**: Shows a Wayland overlay pill for `󰍬 Listening…` and `󱚟 Transcribing…`.

## Requirements

- Arch Linux / Omarchy (or any Wayland + Hyprland setup)
- Python 3.10+
- System packages: `wtype`, `wl-clipboard`, `libnotify` (`notify-send`), `portaudio`
- PipeWire (standard on Omarchy)

## Installation

```bash
./install.sh
```

The installer will:
1. Copy source to `~/.local/share/whistle-dictate/`
2. Create a Python venv with `cactus-compute[mic]`, `sounddevice`, `numpy`, `scipy`
3. Pre-download the Whistle model (~17 MB) so first use is instant
4. Add `SUPER + H` keybinding to `~/.config/hypr/bindings.lua`
5. Create `whistle-dictate` in `~/.local/bin/` and `~/bin/whistle-dictate-toggle`

## Usage

| Action | Key / Command |
|--------|---------------|
| **Toggle Recording** | `SUPER + H` (or run `whistle-dictate`) |
| **Status** | Check `/tmp/whistle_state` (`listening` / `transcribing` / `idle`) |

1. Press `SUPER + H` → "Listening..." notification, state = `listening`
2. Speak naturally
3. Press `SUPER + H` again → "Transcribing..." notification, text typed at cursor, state = `idle`

## Customization

### Keywords (for better recognition of technical terms)

Edit `CUSTOM_KEYWORDS` in `src/whistle_dictate/config.py`:

```python
DEFAULT_KEYWORDS = [
    "Hyprland", "Quickshell", "Omarchy", "Jarvis", "Wayland",
    "GitHub", "API", "Python", "TypeScript", "Linux",
    # Add your own terms here
]
```

### Audio Settings

Modify `Config` in `src/whistle_dictate/config.py`:
- `sample_rate` (default: 16000)
- `max_duration` (default: 30 seconds)
- `type_threshold` (default: 150 chars for clipboard fallback)

## Architecture

```
whistle-dictate (toggle)
    │
    ├─► PID lock (/tmp/whistle_dictate.pid)
    │       ├─ First press: acquire lock, start recording
    │       └─ Second press: SIGINT to PID, stop & transcribe
    │
    ├─► Microphone (sounddevice @ 16kHz mono int16)
    │       └─ Async chunk queue
    │
    ├─► LocalTranscriber (Cactus Whistle)
    │       ├─ Buffer PCM → temp WAV
    │       ├─ cactus.transcribe(language="en", keywords=...)
    │       └─ Clean: strip hallucinations, normalize whitespace
    │
    └─► Typer (wtype / wl-copy + Ctrl+V)
            └─ Injects text into focused window
```

## Uninstall

```bash
./uninstall.sh
```

Removes binaries, share directory, keybinding, and runtime files. Preserves `~/.config/whistle-dictate/`.

## License

MIT — Free for personal and commercial use.