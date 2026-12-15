"""Render GTK offscreen against a disposable setup. No game or network."""
from argparse import Namespace
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import frontend
from frontend import Gdk, GLib, Gtk


def children(widget):
    yield widget
    if isinstance(widget, Gtk.Container):
        for child in widget.get_children():
            yield from children(child)


def settle():
    # GTK sizes a newly selected page on the next frame.
    loop = GLib.MainLoop()
    GLib.timeout_add(60, loop.quit)
    loop.run()


def test_window(width=1280, height=800, ready=True):
    with TemporaryDirectory() as temp:
        root = Path(temp)
        (root / "linux").symlink_to(Path(__file__).resolve().parent)
        (root / "payload").mkdir()
        (root / "payload/check_updates.py").touch()
        (root / "payload/setup_backend.py").touch()
        window = Gtk.OffscreenWindow()
        options = Namespace(instance=7, diagnostic=False)

        def verify(*_):
            if not ready:
                raise ValueError("Place the disc, Title Update 6 and both packs in assets, then choose Prepare from assets.")

        def inspect():
            # OffscreenWindow otherwise sizes to its children's minimum.
            window.set_size_request(*window.get_default_size())
            settle()
            assert window.get_pixbuf()
            buttons = {button.get_label(): button for button in children(window) if isinstance(button, Gtk.Button)}
            scroll = next(w for w in children(window) if isinstance(w, Gtk.ScrolledWindow))

            def press(key, repeat=False):
                event = Gdk.Event.new(Gdk.EventType.KEY_PRESS)
                event.window = window.get_window()
                event.set_device(window.get_display().get_default_seat().get_keyboard())
                event.keyval = key
                event.state = 0
                assert window.emit("key-press-event", event)
                if repeat:
                    assert window.emit("key-press-event", event)
                event.type = Gdk.EventType.KEY_RELEASE
                window.emit("key-release-event", event)

            def visible(*names):
                settle()
                assert window.get_allocated_width() <= width and window.get_allocated_height() <= height
                for name in names:
                    control = buttons[name]
                    assert control.get_mapped(), name
                    x, y = control.translate_coordinates(scroll, 0, 0)
                    assert 0 <= x <= scroll.get_allocated_width() - control.get_allocated_width(), name
                    assert 0 <= y <= scroll.get_allocated_height() - control.get_allocated_height(), (
                        name, y, control.get_allocated_height(), scroll.get_allocated_height(), window.get_size())

            visible("_Play", "_Game files", "_Settings", "_Quit")
            assert buttons["_Play"].get_sensitive() == ready
            assert window.get_focus() == buttons["_Play" if ready else "_Game files"]
            press(Gdk.KEY_Up)
            assert window.get_focus() == buttons["_Quit"]
            press(Gdk.KEY_Up)
            assert window.get_focus() == buttons["_Settings"]
            press(Gdk.KEY_Return)
            diagnostic = buttons["_Save logs for next setup or game only"]
            visible("_Minimize on play", diagnostic.get_label(), "_Check for updates", "_Apply and return")
            profile = window.get_focus()
            assert isinstance(profile, Gtk.SpinButton)
            press(Gdk.KEY_Left)
            assert profile.get_value_as_int() == 6
            press(Gdk.KEY_Right)
            assert profile.get_value_as_int() == 7
            press(Gdk.KEY_Down)
            press(Gdk.KEY_Down)
            assert window.get_focus() == diagnostic
            assert not diagnostic.get_active()
            press(Gdk.KEY_space, repeat=True)
            assert diagnostic.get_active()
            update = next(w for w in children(window) if isinstance(w, Gtk.Label) and w.get_selectable())
            update.show()
            update.set_text("Version 0.1.1 is available. https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.1")
            visible("_Apply and return")
            update.set_text("Long status message. " * 50)
            settle()
            press(Gdk.KEY_Down)
            assert window.get_focus() == buttons["_Check for updates"]
            press(Gdk.KEY_Down)
            assert window.get_focus() == buttons["_Apply and return"]
            visible("_Apply and return")
            press(Gdk.KEY_KP_Enter)
            assert options.diagnostic and "diagnostic" not in (root / "prefs").read_text()
            visible("_Play", "_Game files", "_Settings", "_Quit")
            assert window.get_focus() == buttons["_Settings"]
            with patch.object(frontend, "Thread") as worker:
                press(Gdk.KEY_Up)
                press(Gdk.KEY_Return, repeat=True)
                visible("_Prepare from assets", "_Refresh", "_Back")
                worker.assert_not_called()
                buttons["_Refresh"].clicked()
                press(Gdk.KEY_Escape)
                visible("_Game files")
                assert window.get_focus() == buttons["_Game files"]
                buttons["_Game files"].clicked()
                buttons["_Prepare from assets"].clicked()
                assert worker.call_args.kwargs["args"] == (True,)
                press(Gdk.KEY_Down)
                press(Gdk.KEY_Return)
                worker.assert_called_once()
                assert not options.diagnostic and not diagnostic.get_active()

        area = Namespace(width=width, height=height)
        with patch.object(Gtk, "main", side_effect=inspect), patch.object(Gdk.Monitor, "get_workarea", return_value=area):
            frontend.show(root, options, root / "prefs", {}, verify, None, window)
        window.destroy()
        print(f"PASS offscreen GTK {width}×{height}, focus, overflow and one-shot diagnostics. No game launched.")


if __name__ == "__main__":
    Gtk.Settings.get_default().set_property("gtk-enable-animations", False)
    test_window()
    test_window(640, 400, ready=False)
    test_window(640, 360)
