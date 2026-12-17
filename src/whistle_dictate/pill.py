"""Wayland overlay popup for listening and transcribing states."""

from __future__ import annotations

import argparse
import os
import signal
import subprocess
import sys

try:
    import gi

    gi.require_version("Gdk", "4.0")
    gi.require_version("Gtk", "4.0")
    gi.require_version("Gtk4LayerShell", "1.0")
    from gi.repository import Gdk, GLib, Gtk, Gtk4LayerShell
except (ImportError, ValueError):
    Gdk = GLib = Gtk = Gtk4LayerShell = None

from .config import RUNTIME_DIR, STATE_FILE

PILL_PID_FILE = RUNTIME_DIR / "pill.pid"


class DictationPill:
    """A small non-interactive overlay that follows the daemon state file."""

    def __init__(self) -> None:
        if Gtk is None:
            raise RuntimeError("GTK4 is unavailable")

        self.loop = GLib.MainLoop()
        self.window = Gtk.Window()
        self.window.set_decorated(False)
        self.window.set_resizable(False)
        self.window.set_focusable(False)

        Gtk4LayerShell.init_for_window(self.window)
        Gtk4LayerShell.set_namespace(self.window, "whistle-dictate")
        Gtk4LayerShell.set_layer(self.window, Gtk4LayerShell.Layer.OVERLAY)
        Gtk4LayerShell.set_anchor(self.window, Gtk4LayerShell.Edge.TOP, True)
        Gtk4LayerShell.set_margin(self.window, Gtk4LayerShell.Edge.TOP, 56)
        Gtk4LayerShell.set_keyboard_mode(self.window, Gtk4LayerShell.KeyboardMode.NONE)
        Gtk4LayerShell.set_exclusive_zone(self.window, 0)

        provider = Gtk.CssProvider()
        provider.load_from_data(
            b"""
            window { background: transparent; }
            .pill {
                color: #ffffff;
                background: rgba(28, 28, 35, 0.96);
                border-radius: 999px;
                padding: 8px 18px;
                border: 1px solid rgba(255, 255, 255, 0.14);
                font-family: Inter, sans-serif;
                font-size: 14px;
                font-weight: 600;
            }
            .listening { background: rgba(184, 54, 72, 0.97); }
            .transcribing { background: rgba(188, 119, 32, 0.97); }
            """
        )
        Gtk.StyleContext.add_provider_for_display(
            Gdk.Display.get_default(), provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
        )

        self.label = Gtk.Label()
        self.label.add_css_class("pill")
        self.window.set_child(self.label)
        self._state = ""

    def update(self) -> bool:
        state = STATE_FILE.read_text().strip() if STATE_FILE.exists() else "idle"
        if state != self._state:
            self._state = state
            self.label.remove_css_class("listening")
            self.label.remove_css_class("transcribing")
            if state == "listening":
                self.label.set_text("󰍬  Listening…")
                self.label.add_css_class("listening")
                self.window.present()
            elif state == "transcribing":
                self.label.set_text("󱚟  Transcribing…")
                self.label.add_css_class("transcribing")
                self.window.present()
            else:
                self.loop.quit()
                return False
        return True

    def run(self) -> None:
        self.update()
        if self._state == "idle":
            return
        GLib.timeout_add(50, self.update)
        self.loop.run()
        self.window.close()


def _write_state(state: str) -> None:
    RUNTIME_DIR.mkdir(parents=True, exist_ok=True)
    STATE_FILE.write_text(state)


def _start_popup() -> None:
    if PILL_PID_FILE.exists():
        try:
            os.kill(int(PILL_PID_FILE.read_text()), 0)
            return
        except (ProcessLookupError, ValueError):
            PILL_PID_FILE.unlink(missing_ok=True)

    process = subprocess.Popen(
        [sys.executable, "-m", "whistle_dictate.pill", "--watch"],
        start_new_session=True,
        env=os.environ.copy(),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    RUNTIME_DIR.mkdir(parents=True, exist_ok=True)
    PILL_PID_FILE.write_text(str(process.pid))


def _stop_popup() -> None:
    if PILL_PID_FILE.exists():
        try:
            os.kill(int(PILL_PID_FILE.read_text()), signal.SIGTERM)
        except (ProcessLookupError, ValueError):
            pass
        PILL_PID_FILE.unlink(missing_ok=True)


def show_listening() -> None:
    _start_popup()


def show_transcribing() -> None:
    _start_popup()

def hide_pill() -> None:
    _write_state("idle")
    _stop_popup()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--watch", action="store_true")
    args = parser.parse_args()
    if not args.watch:
        parser.error("--watch is required")
    try:
        Gtk.init()
        DictationPill().run()
    except Exception as exc:
        print(f"whistle popup unavailable: {exc}", file=sys.stderr)
        return 1
    finally:
        PILL_PID_FILE.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())