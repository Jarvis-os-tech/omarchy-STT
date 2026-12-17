#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SHARE_DIR="$HOME/.local/share/whistle-dictate"
BIN_DIR="$HOME/.local/bin"
CONFIG_DIR="$HOME/.config/whistle-dictate"
PLUGIN_DIR="$HOME/.config/omarchy/plugins"

echo "========================================="
echo "   Installing Whistle Dictate (Local STT)"
echo "========================================="

# 1. Directories
mkdir -p "$SHARE_DIR" "$BIN_DIR" "$CONFIG_DIR" "$PLUGIN_DIR"

# 2. Copy source and binary files
rm -rf "$SHARE_DIR/src" "$SHARE_DIR/bin"
cp -r "$SCRIPT_DIR/src" "$SCRIPT_DIR/bin" "$SHARE_DIR/"

# 3. Create command-line binaries
ln -sf "$SHARE_DIR/bin/whistle-dictate" "$BIN_DIR/whistle-dictate"
ln -sf "$SHARE_DIR/bin/omarchy-dictation-whistle" "$BIN_DIR/omarchy-dictation-whistle"
chmod +x "$SHARE_DIR/bin/whistle-dictate" "$SHARE_DIR/bin/omarchy-dictation-whistle"

# 4. Setup Python virtual environment with dependencies
echo ""
echo "Setting up Python virtual environment..."
VENV_DIR="$SHARE_DIR/.venv"
if [ ! -d "$VENV_DIR" ]; then
    python3 -m venv "$VENV_DIR"
fi
"$VENV_DIR/bin/pip" install --quiet --upgrade pip
"$VENV_DIR/bin/pip" install --quiet cactus-compute[mic] sounddevice numpy scipy pygobject

# 5. Pre-warm Whistle model download
echo ""
echo "Pre-warming Whistle model (downloads ~17MB on first run)..."
"$VENV_DIR/bin/python" -c "
import os
os.environ['CACTUS_TELEMETRY'] = '0'
import cactus
import numpy as np
import scipy.io.wavfile as wav
import tempfile
rate = 16000
data = np.zeros(rate, dtype=np.float32)
with tempfile.NamedTemporaryFile(suffix='.wav', delete=False) as f:
    wav_path = f.name
wav.write(wav_path, rate, data)
cactus.transcribe(wav_path, language='en')
import os
os.unlink(wav_path)
print('Whistle model ready!')
"

# 6. Update wrapper to use venv
cat > "$SHARE_DIR/bin/whistle-dictate" << 'EOF'
#!/usr/bin/env bash
export LD_PRELOAD="/usr/lib/libgtk4-layer-shell.so${LD_PRELOAD:+:$LD_PRELOAD}"

SOURCE="${BASH_SOURCE[0]}"
while [ -h "$SOURCE" ]; do
  DIR="$(cd -P "$(dirname "$SOURCE")" && pwd)"
  SOURCE="$(readlink "$SOURCE")"
  [[ $SOURCE != /* ]] && SOURCE="$DIR/$SOURCE"
done
DIR="$(cd -P "$(dirname "$SOURCE")/.." && pwd)"

export PYTHONPATH="$DIR/src${PYTHONPATH:+:$PYTHONPATH}"
exec "$DIR/.venv/bin/python" -m whistle_dictate.cli "$@"
EOF
chmod +x "$SHARE_DIR/bin/whistle-dictate"

# 7. Check system dependencies
echo ""
echo "Checking system dependencies:"
for dep in wtype wl-copy notify-send python3; do
  if command -v "$dep" >/dev/null 2>&1; then
    echo "  [OK] $dep is installed"
  else
    echo "  [WARNING] $dep is missing (install via: sudo pacman -S wtype wl-clipboard libnotify)"
  fi
done

# 7b. Optional: notification daemon check
if ! pgrep -x "mako\|dunst\|swaync" >/dev/null; then
  echo "  [INFO] No notification daemon running. Install 'mako' for desktop notifications:"
  echo "         sudo pacman -S mako"
fi

# 8. Make Whistle the Omarchy dictation backend and disable Superwhisper.
if command -v omarchy-dictation-use >/dev/null 2>&1; then
  omarchy-dictation-use whistle
fi
if command -v superwhisper >/dev/null 2>&1; then
  superwhisper shortcuts set toggle none >/dev/null 2>&1 || true
  superwhisper shortcuts set hold none >/dev/null 2>&1 || true
  systemctl --user disable --now superwhisper.service >/dev/null 2>&1 || true
fi

# 9. Setup Hyprland keybinding if missing
HYPR_BINDINGS="$HOME/.config/hypr/bindings.lua"
if [ -f "$HYPR_BINDINGS" ]; then
  if ! grep -q "whistle-dictate" "$HYPR_BINDINGS"; then
    echo ""
    echo "Adding voice dictation keybinding to $HYPR_BINDINGS..."
    cat << 'EOF' >> "$HYPR_BINDINGS"

-- whistle-dictate voice dictation (local Whisper via Cactus Whistle)
if o.cmd_present("whistle-dictate") then
  o.bind("SUPER + H", "Voice Dictation", "whistle-dictate")
end
EOF
    if command -v hyprctl >/dev/null 2>&1; then
      hyprctl reload >/dev/null 2>&1 || true
    fi
  fi
fi

# 9. Create toggle wrapper in /home/gopi/bin for backward compatibility
mkdir -p "$HOME/bin/whistle-dictate"
ln -sf "$SHARE_DIR/bin/whistle-dictate" "$HOME/bin/whistle-dictate/whistle-dictate"
ln -sf "$SHARE_DIR/bin/whistle-dictate" "$HOME/bin/whistle-dictate-toggle"

echo ""
echo "Installation complete!"
echo "Binary:     $BIN_DIR/whistle-dictate"
echo "Config:     $CONFIG_DIR/ (keywords in source)"
echo "Hotkey:     SUPER + H (toggle recording)"
echo "State file: /tmp/whistle_state (listening/transcribing/idle)"
echo "========================================="