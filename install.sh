#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SHARE_DIR="$HOME/.local/share/whistle-dictate"
BIN_DIR="$HOME/.local/bin"
CONFIG_DIR="$HOME/.config/whistle-dictate"

echo "========================================="
echo "   Installing Whistle Dictate (C++20)"
echo "========================================="

# 1. Check build & runtime dependencies
for dep in cmake g++ pkg-config wtype wl-copy; do
  if ! command -v "$dep" >/dev/null 2>&1; then
    echo "Missing required dependency: $dep" >&2
    exit 1
  fi
done

# 2. Sync source to ~/.local/share/whistle-dictate
mkdir -p "$SHARE_DIR" "$BIN_DIR" "$CONFIG_DIR"
rm -rf "$SHARE_DIR/src" "$SHARE_DIR/tests" "$SHARE_DIR/bin"
cp -r "$SCRIPT_DIR/src" "$SCRIPT_DIR/tests" "$SCRIPT_DIR/bin" "$SHARE_DIR/"
cp "$SCRIPT_DIR/CMakeLists.txt" "$SHARE_DIR/"

# 3. Build C++ binary and tests
cmake -S "$SHARE_DIR" -B "$SHARE_DIR/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$SHARE_DIR/build" -j

# 4. Link binaries in PATH
ln -sf "$SHARE_DIR/build/whistle-dictate" "$BIN_DIR/whistle-dictate"
ln -sf "$SHARE_DIR/bin/omarchy-dictation-whistle" "$BIN_DIR/omarchy-dictation-whistle"
chmod +x "$SHARE_DIR/bin/omarchy-dictation-whistle"

# 5. Select Whistle as Omarchy dictation backend and disable Superwhisper if present
if command -v omarchy-dictation-use >/dev/null 2>&1; then
  omarchy-dictation-use whistle
fi
if command -v superwhisper >/dev/null 2>&1; then
  superwhisper shortcuts set toggle none >/dev/null 2>&1 || true
  superwhisper shortcuts set hold none >/dev/null 2>&1 || true
  systemctl --user disable --now superwhisper.service >/dev/null 2>&1 || true
fi

# 6. Setup Hyprland keybinding if missing
HYPR_BINDINGS="$HOME/.config/hypr/bindings.lua"
if [ -f "$HYPR_BINDINGS" ] && ! grep -q "whistle-dictate" "$HYPR_BINDINGS"; then
  cat << 'EOF' >> "$HYPR_BINDINGS"

-- whistle-dictate voice dictation (local Whisper via Cactus Whistle)
if o.cmd_present("whistle-dictate") then
  o.bind("SUPER + H", "Voice Dictation", "whistle-dictate")
end
EOF
  command -v hyprctl >/dev/null 2>&1 && hyprctl reload >/dev/null 2>&1 || true
fi

echo "Installation complete!"
echo "Binary: $BIN_DIR/whistle-dictate"
echo "Config: $CONFIG_DIR/config.ini"
