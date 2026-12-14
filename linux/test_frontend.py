"""Render GTK offscreen against a disposable setup. No game or network."""
from argparse import Namespace
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import frontend
from frontend import Gtk


def children(widget):
    yield widget
    if isinstance(widget, Gtk.Container):
        for child in widget.get_children():
            yield from children(child)


def test_window():
    with TemporaryDirectory() as temp:
        root = Path(temp)
        (root / "linux").symlink_to(Path(__file__).resolve().parent)
        (root / "payload").mkdir()
        (root / "payload/check_updates.py").touch()
        (root / "payload/setup_backend.py").touch()
        window = Gtk.OffscreenWindow()
        options = Namespace(instance=7, diagnostic=False)

        def inspect():
            while Gtk.events_pending():
                Gtk.main_iteration()
            assert window.get_pixbuf()
            buttons = {button.get_label(): button for button in children(window) if isinstance(button, Gtk.Button)}
            assert "_Prepare from assets" in buttons and "_Check for updates" in buttons
            buttons["_Settings"].clicked()
            diagnostic = buttons["_Save logs for next setup or game only"]
            assert not diagnostic.get_active()
            diagnostic.set_active(True)
            buttons["_Apply and return"].clicked()
            assert options.diagnostic and "diagnostic" not in (root / "prefs").read_text()
            with patch.object(frontend, "Thread") as worker:
                buttons["_Game files"].clicked()
                buttons["_Prepare from assets"].clicked()
                assert worker.call_args.kwargs["args"] == (True,)
                assert not options.diagnostic and not diagnostic.get_active()

        with patch.object(Gtk, "main", side_effect=inspect):
            frontend.show(root, options, root / "prefs", {}, lambda *_: None, None, window)
        window.destroy()
        print("PASS offscreen GTK, update button, one-shot setup diagnostics. No game launched.")


if __name__ == "__main__":
    test_window()
