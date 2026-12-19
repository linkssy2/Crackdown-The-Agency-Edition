"""Render GTK offscreen against a disposable setup. No game or network."""
from argparse import Namespace
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Event, current_thread, main_thread
from time import monotonic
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


def wait_for(condition):
    deadline = monotonic() + 5
    while not condition():
        assert monotonic() < deadline, "GTK operation timed out"
        settle()


def test_window(width=1280, height=800, ready=True):
    with TemporaryDirectory() as temp:
        root = Path(temp)
        (root / "linux").symlink_to(Path(__file__).resolve().parent)
        (root / "payload").mkdir()
        (root / "payload/check_updates.py").write_text("print('update|v0.1.4')\n")
        (root / "payload/incremental.py").write_text(
            "import sys\nfrom pathlib import Path\nassert sys.argv[1:] == ['--install', 'v0.1.4']\n"
            "print('progress 0.5 Checking files', flush=True)\n"
            "if not Path('retry').exists():\n    Path('retry').touch()\n    sys.exit('Download failed')\n"
            "print('Update installed.')\n")
        (root / "payload/setup_backend.py").write_text(
            "import sys\nfrom pathlib import Path\nassert sys.argv[1:] == ['prepare', '--diagnostic']\n"
            "Path('prepared').touch()\n")
        window = Gtk.OffscreenWindow()
        options = Namespace(instance=7, diagnostic=False)

        def built(_):
            return ready or (root / "prepared").is_file()

        def verify(_, opts):
            if getattr(opts, "renderer", "vulkan") == "vulkan" and not built(root):
                raise ValueError("Place the disc, Title Update 6 and both packs in assets, then choose Prepare from assets.")
            return root / "windows", [], {}

        states = dict(game="missing", update="ready", dlc1="invalid", dlc2="multiple", build="missing")
        release_disc = Event()
        scan_error = False

        def scan(_, report):
            assert current_thread() != main_thread()
            if scan_error:
                raise ValueError("Cannot read the assets directory.")
            report("update", states["update"])
            assert release_disc.wait(5)
            for key, value in states.items():
                report(key, value)
            return dict(states)

        def inspect():
            nonlocal scan_error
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

            primary_name = "_Play" if ready else "_Install"
            primary = buttons[primary_name]
            buttons["_Play"] = primary
            visible(primary_name, "_Game files", "_Mods", "_Settings", "_Quit")
            assert primary.get_sensitive() and window.get_focus() == primary
            assert not any("Profile 7" in w.get_text() for w in children(window) if isinstance(w, Gtk.Label))
            if not ready:
                press(Gdk.KEY_Return)
            else:
                buttons["_Game files"].clicked()
            report = next(w for w in children(window) if isinstance(w, Gtk.Label) and "Game disc —" in w.get_text())
            wait_for(lambda: "Title Update 6 — Verified" in report.get_text())
            prepare = buttons["_Prepare from assets"]
            assert "Game disc — Checking…" in report.get_text() and not prepare.is_sensitive()
            release_disc.set()
            wait_for(lambda: buttons["_Refresh"].is_sensitive())
            for phrase in ("Game disc — Missing", "Free-For-All Pack — Invalid", "Four-Play Pack — Multiple matches"):
                assert phrase in report.get_text()
            assert not prepare.is_sensitive()
            press(Gdk.KEY_Escape)
            if not ready:
                assert window.get_focus() == primary
            actions = []
            def mod(_, opts, action, progress):
                assert current_thread() != main_thread()
                actions.append(action)
                progress(.4, "Checking")
                if len(actions) == 1:
                    raise ValueError("Try again.")
                return {"status":"available|Ready", "install":"enabled|Installed",
                        "disable":"disabled|Disabled", "enable":"enabled|Enabled"}[action]

            with patch.object(frontend, "manage_mod", mod):
                primary.grab_focus()
                press(Gdk.KEY_Down)
                press(Gdk.KEY_Down)
                assert window.get_focus() == buttons["_Mods"]
                for text in ("_Retry", "_Download and install", "_Disable", "_Enable", "_Disable"):
                    press(Gdk.KEY_Return, repeat=True)
                    control = buttons["_Download and install"]
                    wait_for(lambda: control.is_sensitive() and control.get_label() == text)
                    visible("_Download and install", "_Main menu")
                    assert window.get_focus() == control
                assert actions == ["status","status","install","disable","enable"]
                press(Gdk.KEY_Escape)
                assert window.get_focus() == buttons["_Mods"]
            primary.grab_focus()
            press(Gdk.KEY_Up)
            assert window.get_focus() == buttons["_Quit"]
            press(Gdk.KEY_Up)
            assert window.get_focus() == buttons["_Settings"]
            press(Gdk.KEY_Return)
            diagnostic = buttons["_Save logs for next setup or game only"]
            intro = buttons["Skip _intro"]
            visible("_Minimize on play", "Skip _intro", diagnostic.get_label(), "_Check for updates", "_Apply and return")
            profile = window.get_focus()
            assert isinstance(profile, Gtk.SpinButton)
            press(Gdk.KEY_Left)
            assert profile.get_value_as_int() == 6
            press(Gdk.KEY_Right)
            assert profile.get_value_as_int() == 7
            press(Gdk.KEY_Down)
            press(Gdk.KEY_Down)
            assert window.get_focus() == intro and intro.get_active()
            press(Gdk.KEY_space, repeat=True)
            assert not intro.get_active()
            press(Gdk.KEY_Escape)
            assert not (root / "prefs").exists()
            press(Gdk.KEY_Return)
            assert intro.get_active()
            intro.grab_focus()
            press(Gdk.KEY_Return)
            assert not intro.get_active()
            press(Gdk.KEY_Down)
            assert window.get_focus() == diagnostic
            assert not diagnostic.get_active()
            press(Gdk.KEY_space, repeat=True)
            assert diagnostic.get_active()
            press(Gdk.KEY_Down)
            renderer = window.get_focus()
            assert "Vulkan (native)" in renderer.get_label()
            press(Gdk.KEY_Right)
            assert "Direct3D 12 (Proton)" in renderer.get_label()
            press(Gdk.KEY_Right)
            assert "Direct3D 11 (Proton)" in renderer.get_label()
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
            assert options.renderer == json.loads((root / "prefs").read_text())["renderer"] == "d3d11"
            assert options.skip_intro is json.loads((root / "prefs").read_text())["skip_intro"] is False
            visible("_Play", "_Game files", "_Settings", "_Quit")
            assert window.get_focus() == buttons["_Settings"]
            buttons["_Mods"].clicked()
            wait_for(lambda: buttons["_Main menu"].is_sensitive())
            assert not buttons["_Download and install"].get_visible()
            assert window.get_focus() == buttons["_Main menu"]
            press(Gdk.KEY_Escape)
            buttons["_Game files"].clicked()
            assert not prepare.is_sensitive()
            prepare.clicked()
            assert not (root / "prepared").exists()
            press(Gdk.KEY_Escape)
            buttons["_Settings"].clicked()
            assert not intro.get_active()
            intro.clicked()
            renderer.grab_focus()
            press(Gdk.KEY_Return)
            assert "Vulkan (native)" in renderer.get_label()
            buttons["_Apply and return"].clicked()
            assert options.skip_intro is json.loads((root / "prefs").read_text())["skip_intro"] is True
            press(Gdk.KEY_Up)
            press(Gdk.KEY_Up)
            press(Gdk.KEY_Return, repeat=True)
            wait_for(lambda: buttons["_Refresh"].is_sensitive())
            visible("_Prepare from assets", "_Refresh", "_Back")
            scan_error = True
            buttons["_Refresh"].clicked()
            wait_for(lambda: report.get_text() == "Cannot read the assets directory.")
            assert not prepare.is_sensitive()
            scan_error = False
            states.update(game="ready", dlc1="installed", dlc2="ready")
            buttons["_Refresh"].clicked()
            wait_for(prepare.is_sensitive)
            assert "Free-For-All Pack — Installed and verified" in report.get_text()
            press(Gdk.KEY_Escape)
            assert window.get_focus() == buttons["_Game files"]
            buttons["_Game files"].clicked()
            wait_for(prepare.is_sensitive)
            prepare.clicked()
            assert not options.diagnostic and not diagnostic.get_active()
            press(Gdk.KEY_Down)
            press(Gdk.KEY_Return)
            wait_for(lambda: (root / "prepared").is_file() and primary.get_mapped() and primary.get_label() == "_Play")
            assert options.instance == json.loads((root / "prefs").read_text())["instance"] == 7
            buttons["_Settings"].clicked()
            check = buttons["_Check for updates"]
            check.clicked()
            wait_for(check.is_sensitive)
            assert check.get_label() == "_Install v0.1.4 and close launcher"
            assert "saves, settings, mods and assets" in update.get_text() and not (root / "retry").exists()
            check.clicked()
            assert not buttons["_Apply and return"].is_sensitive()
            assert window.emit("delete-event", Gdk.Event.new(Gdk.EventType.DELETE))
            press(Gdk.KEY_Escape)
            wait_for(check.is_sensitive)
            assert check.get_label() == "_Check for updates" and update.get_text() == "Download failed"
            assert window.get_focus() == check
            check.clicked()
            wait_for(check.is_sensitive)
            with patch.object(Gtk, "MessageDialog") as dialog:
                check.clicked()
                wait_for(lambda: not window.get_visible())
                assert dialog.call_args.kwargs["text"] == "Update installed."
                dialog.return_value.run.assert_called_once()

        area = Namespace(width=width, height=height)
        with patch.object(Gtk, "main", side_effect=inspect), patch.object(Gdk.Monitor, "get_workarea", return_value=area), \
                patch.object(frontend.setup_backend, "prepared_build", built), patch.object(frontend.setup_backend, "scan_assets", scan):
            frontend.show(root, options, root / "prefs", {}, verify, None, window)
        window.destroy()
        print(f"PASS offscreen GTK {width}×{height}, Install/Play, focus, overflow, diagnostics, update confirmation, retry and close.")


if __name__ == "__main__":
    Gtk.Settings.get_default().set_property("gtk-enable-animations", False)
    test_window()
    test_window(640, 400, ready=False)
    test_window(640, 360)
