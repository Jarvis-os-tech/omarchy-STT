"""Text injection via wtype and wl-copy (Wayland)."""

from __future__ import annotations

import subprocess


def type_text(text: str, threshold: int = 150) -> None:
    """Inject text into focused window.
    
    - Short text (< threshold): direct wtype
    - Long text (>= threshold): clipboard + Ctrl+V
    """
    if not text:
        return
    
    text = text.strip()
    if not text:
        return
    
    # Append trailing space for natural sentence flow
    text = text + " "
    
    if len(text) < threshold:
        # Direct wtype for short text
        escaped = text.replace('"', '\\"').replace("'", "\\'")
        subprocess.run(["wtype", escaped], check=False)
    else:
        # Clipboard + paste for long text
        subprocess.run(["wl-copy", text], check=False)
        subprocess.run(["wtype", "-M", "ctrl", "v", "-m", "ctrl"], check=False)