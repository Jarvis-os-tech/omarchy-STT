#!/usr/bin/env bash
set -euo pipefail

echo "========================================="
echo "   Uninstalling Whistle Dictate"
echo "========================================="

# Remove binaries
rm -f "$HOME/.local/bin/whistle-dictate"
rm -f "$HOME/bin/whistle-dictate/whistle-dictate"
rm -f "$HOME/bin/whistle-dictate-toggle"

# Remove share directory
rm -rf "$HOME/.local/share/whistle-dictate"

# Remove config directory (preserves any custom keywords if user wants)
# rm -rf "$HOME/.config/whistle-dictate"

# Remove keybinding from Hyprland
HYPR_BINDINGS="$HOME/.config/hypr/bindings.lua"
if [ -f "$HYPR_BINDINGS" ]; then
  # Remove the whistle-dictate block
  sed -i '/-- whistle-dictate voice dictation/,/^end$/d' "$HYPR_BINDINGS"
  if command -v hyprctl >/dev/null 2>&1; then
    hyprctl reload >/dev/null 2>&1 || true
  fi
fi

# Clean up runtime files
rm -f /tmp/whistle_dictate.pid /tmp/whistle_state

echo "Uninstall complete!"
echo "========================================="