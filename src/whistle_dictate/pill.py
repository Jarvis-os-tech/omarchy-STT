"""Optional GTK4 floating pill overlay for dictation status.

Falls back gracefully if GTK Layer Shell is not available.
"""

from __future__ import annotations

try:
    import gi

    gi.require_version("Gtk", "4.0")
    gi.require_version("GtkLayerShell", "0.1")
    from gi.repository import Gtk, GtkLayerShell, Gdk

    _GTK_AVAILABLE = True
except (ImportError, ValueError):
    _GTK_AVAILABLE = False


class DictationPill:
    """Floating pill window showing dictation state."""

    def __init__(self):
        if not _GTK_AVAILABLE:
            raise RuntimeError("GTK Layer Shell not available")

        self.window = Gtk.Window()
        self.window.set_decorated(False)
        self.window.set_resizable(False)
        self.window.set_default_size(1, 1)

        # Layer shell setup
        GtkLayerShell.init_for_window(self.window)
        GtkLayerShell.set_layer(self.window, GtkLayerShell.Layer.OVERLAY)
        GtkLayerShell.set_anchor(self.window, GtkLayerShell.Edge.TOP, True)
        GtkLayerShell.set_anchor(self.window, GtkLayerShell.Edge.BOTTOM, False)
        GtkLayerShell.set_anchor(self.window, GtkLayerShell.Edge.LEFT, False)
        GtkLayerShell.set_anchor(self.window, GtkLayerShell.Edge.RIGHT, False)
        GtkLayerShell.set_margin(self.window, GtkLayerShell.Edge.TOP, 60)
        GtkLayerShell.set_exclusive_zone(self.window, 0)
        GtkLayerShell.set_keyboard_mode(self.window, GtkLayerShell.KeyboardMode.NONE)

        # CSS styling
        css = b"""
        .pill {
            background-color: rgba(30, 30, 30, 0.95);
            border-radius: 999px;
            padding: 8px 16px;
            border: 1px solid rgba(255, 255, 255, 0.1);
        }
        .pill.listening {
            background-color: rgba(220, 50, 50, 0.95);
        }
        .pill.transcribing {
            background-color: rgba(255, 165, 0, 0.95);
        }
        .label {
            color: white;
            font-family: "Inter", "JetBrains Mono", monospace;
            font-size: 13px;
            font-weight: 500;
        }
        """
        provider = Gtk.CssProvider()
        provider.load_from_data(css)
        Gtk.StyleContext.add_provider_for_display(
            Gdk.Display.get_default(), provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
        )

        # Label
        self.label = Gtk.Label(label="")
        self.label.add_css_class("label")
        self.window.add_css_class("pill")
        self.window.set_child(self.label)

    def show_listening(self) -> None:
        self.window.remove_css_class("transcribing")
        self.window.add_css_class("listening")
        self.label.set_text("󰍬 Listening...")
        self.window.present()

    def show_transcribing(self) -> None:
        self.window.remove_css_class("listening")
        self.window.add_css_class("transcribing")
        self.label.set_text("󱚟 Transcribing...")
        self.window.present()

    def hide(self) -> None:
        self.window.set_visible(False)

    def destroy(self) -> None:
        self.window.destroy()


_pill_instance: DictationPill | None = None


def _get_pill() -> DictationPill | None:
    global _pill_instance
    if _pill_instance is None and _GTK_AVAILABLE:
        try:
            _pill_instance = DictationPill()
        except Exception:
            return None
    return _pill_instance


def show_listening() -> None:
    pill = _get_pill()
    if pill:
        pill.show_listening()
    else:
        # Fallback: notification handled by caller
        pass


def show_transcribing() -> None:
    pill = _get_pill()
    if pill:
        pill.show_transcribing()
    else:
        # Fallback: notification handled by caller
        pass


def hide_pill() -> None:
    global _pill_instance
    if _pill_instance:
        _pill_instance.hide()