"""Render GTK offscreen against a disposable setup. No game or network."""
from argparse import Namespace
import json
import os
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


def test_title_art():
    """Art can change underneath the UI. Never write files or start installation."""
    with TemporaryDirectory() as temp:
        root = Path(temp) / "package"
        root.mkdir()
        (root / "linux").symlink_to(Path(__file__).resolve().parent)
        data = Path(temp) / "Player data 雪"
        window = Gtk.OffscreenWindow()
        options = Namespace(instance=7, diagnostic=False, renderer="vulkan")
        image = frontend.GdkPixbuf.Pixbuf.new(frontend.GdkPixbuf.Colorspace.RGB, False, 8, 64, 36)
        image.fill(0x2266CCFF)
        ok, png = image.save_to_bufferv("png", [], [])
        assert ok
        stamp = ()
        reads = []
        gate = Event()

        def load(folder):
            assert current_thread() != main_thread() and folder == data / "assets"
            reads.append(stamp)
            if stamp == ("damaged",):
                raise ValueError("Missing scene")
            if stamp == ("old",):
                assert gate.wait(4)
            if not stamp:
                return {}
            return dict.fromkeys(frontend.title_art.IMAGES, png)

        def inspect():
            nonlocal stamp
            settle()
            tick = timer.call_args.args[1]
            native = lambda: window.get_child().get_style_context().has_class("native")
            title = next(item for item in children(window) if item.get_name() == "title")
            stack = next(item for item in children(window) if isinstance(item, Gtk.Stack))
            assert stack.get_transition_type() == Gtk.StackTransitionType.NONE
            assert not reads and title.get_visible() and not native()
            stamp = ("old",)
            tick()
            wait_for(lambda: reads)
            stamp = ("damaged",)
            gate.set()
            wait_for(lambda: tick() and len(reads) == 2)
            settle()
            assert title.get_visible() and not native()
            stamp = ("disc",)
            tick()
            wait_for(native)
            assert not title.get_visible()
            tick()
            settle()
            assert len(reads) == 3
            stamp = ()
            tick()
            wait_for(lambda: not native())
            assert title.get_visible() and not data.exists()

        timer_id = GLib.timeout_add_seconds(60, lambda: False)
        with patch.object(frontend.title_art, "signature", lambda _: stamp), \
                patch.object(frontend.title_art, "artwork", load), \
                patch.object(GLib, "timeout_add_seconds", return_value=timer_id) as timer, \
                patch.object(Gtk, "main", side_effect=inspect):
            frontend.show(root, options, data / "prefs", {}, lambda *_: (data, [], {}), None, window)
            window.destroy()
            assert GLib.MainContext.default().find_source_by_id(timer_id) is None
        print("PASS GTK menu art, stale load, damaged media, insertion, reuse, removal and reduced motion")


def test_managed_settings():
    for flag, message in (("RECOMPLAUNCHER", "Updates via RecompLauncher"),
                          ("CRACKDOWN_APPIMAGE", None)):
        with TemporaryDirectory() as temp:
            root = Path(temp) / "package"
            (root / "payload").mkdir(parents=True)
            (root / "linux").symlink_to(Path(__file__).resolve().parent)
            (root / "payload/check_updates.py").touch()
            prefs = Path(temp) / "Player data 雪/linux-launcher.json"
            window = Gtk.OffscreenWindow()
            options = Namespace(instance=7, diagnostic=False, renderer="vulkan")
            def inspect():
                settle()
                buttons = {b.get_label():b for b in children(window) if isinstance(b, Gtk.Button)}
                buttons["_Settings"].clicked()
                settle()
                assert not any("Renderer" in name for name in buttons if name)
                if message:
                    assert message in [label.get_text() for label in children(window) if isinstance(label, Gtk.Label)]
                    assert not any("update" in name.lower() for name in buttons if name)
                else:
                    button = buttons["_Check for updates"]
                    url = "https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v1.0.0"
                    response = Namespace(stdout="Replace the AppImage with v1.0.0 from " + url, returncode=0)
                    with patch.object(frontend.subprocess, "run", return_value=response):
                        button.clicked()
                        wait_for(button.get_sensitive)
                    status = next(w for w in children(window) if isinstance(w, Gtk.Label) and w.get_selectable())
                    assert url in status.get_label() and "release v1.0.0" in status.get_text()
                    assert button.get_label() == "_Check for updates"
                buttons["_Apply and return"].clicked()
                assert json.loads(prefs.read_text())["renderer"] == "vulkan"
                assert not (root / prefs.name).exists()
            env = {"RECOMPLAUNCHER":"", "RECOMPLAUNCHER_DATA":"", "CRACKDOWN_APPIMAGE":"", "CRACKDOWN_DATA":""}
            env[flag] = "1"
            env["RECOMPLAUNCHER_DATA" if flag == "RECOMPLAUNCHER" else "CRACKDOWN_DATA"] = str(prefs.parent)
            with patch.dict(os.environ, env), patch.object(Gtk, "main", side_effect=inspect), \
                    patch.object(frontend.subprocess, "Popen") as child:
                frontend.show(root, options, prefs, {}, lambda *_: (prefs.parent, [], {}), None, window)
                child.assert_not_called()
            window.destroy()
            print("PASS managed settings", flag, "native Vulkan, writable preferences, update controls")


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
                raise ValueError("Place the disc and Title Update 6 in assets, then choose Prepare from assets.")
            return root / "windows", [], {}

        states = dict(game="missing", update="ready", build="missing")
        packs = dict(dlc1="invalid", dlc2="multiple")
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
            visible(primary_name, "_Game files", "_DLC", "_Mods", "_Settings", "_Quit")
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
            assert "Game disc — Missing" in report.get_text() and "DLC is optional" in report.get_text()
            assert "Pack —" not in report.get_text()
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
            update.set_text("Version 0.1.1 is available. https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.1")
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
            press(Gdk.KEY_Up)
            press(Gdk.KEY_Return, repeat=True)
            wait_for(lambda: buttons["_Refresh"].is_sensitive())
            visible("_Prepare from assets", "_Refresh", "_Back")
            scan_error = True
            buttons["_Refresh"].clicked()
            wait_for(lambda: report.get_text() == "Cannot read the assets directory.")
            assert not prepare.is_sensitive()
            scan_error = False
            states.update(game="ready")
            buttons["_Refresh"].clicked()
            wait_for(prepare.is_sensitive)
            assert "Game disc — Verified" in report.get_text()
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

            def install(folder, key, source, say):
                assert current_thread() != main_thread() and folder == root
                if source is not None:
                    assert source == root / "wrong pack.zip" and key == "dlc2"
                    raise ValueError("Unsupported pack.")
                packs[key] = "installed"

            with patch.object(frontend.setup_backend, "scan_dlc", side_effect=lambda _: packs.copy()), \
                    patch.object(frontend.setup_backend, "install_dlc", side_effect=install) as add, \
                    patch.object(frontend.setup_backend, "verify_dlc") as verify_pack:
                buttons["_DLC"].clicked()
                rescan = buttons["_Rescan DLC"]
                wait_for(rescan.is_sensitive)
                details = next(w for w in children(window) if isinstance(w, Gtk.Label) and "Free-For-All Pack —" in w.get_text())
                assert "Free-For-All Pack — Invalid" in details.get_text() and "Four-Play Pack — Multiple matches" in details.get_text()
                with patch.object(Gtk, "FileChooserDialog") as picker:
                    picker.return_value.run.side_effect = [Gtk.ResponseType.CANCEL, Gtk.ResponseType.OK]
                    picker.return_value.get_filename.return_value = str(root / "wrong pack.zip")
                    buttons["Four-Play Pack"].clicked()
                    add.assert_not_called()
                    buttons["Four-Play Pack"].clicked()
                    wait_for(rescan.is_sensitive)
                    assert "Unsupported pack." in details.get_text() and packs["dlc2"] == "multiple"
                    add.reset_mock()
                packs.update(dlc1="ready", dlc2="missing")
                rescan.clicked()
                wait_for(rescan.is_sensitive)
                control = buttons["Free-For-All Pack"]
                visible("Free-For-All Pack", "Four-Play Pack", "_Rescan DLC", "_Return")
                assert control.get_label() == "Install Free-For-All Pack" and window.get_focus() == control
                add.assert_not_called()
                press(Gdk.KEY_Return, repeat=True)
                wait_for(rescan.is_sensitive)
                assert control.get_label() == "Verify Free-For-All Pack" and packs["dlc2"] == "missing"
                press(Gdk.KEY_Return)
                wait_for(rescan.is_sensitive)
                assert verify_pack.call_args.args[:2] == (root, "dlc1")
                packs.update(dlc2="damaged")
                rescan.clicked()
                wait_for(rescan.is_sensitive)
                assert buttons["Four-Play Pack"].get_label() == "Repair Four-Play Pack"
                press(Gdk.KEY_Down)
                press(Gdk.KEY_Return)
                wait_for(rescan.is_sensitive)
                assert packs == dict(dlc1="installed", dlc2="installed") and add.call_count == 2
                press(Gdk.KEY_Escape)
                assert window.get_focus() == buttons["_DLC"]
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
        print(f"PASS offscreen GTK {width}×{height}, Install/Play, optional DLC, focus, overflow, diagnostics, update confirmation, retry and close.")


if __name__ == "__main__":
    Gtk.Settings.get_default().set_property("gtk-enable-animations", False)
    test_title_art()
    test_managed_settings()
    test_window()
    test_window(640, 400, ready=False)
    test_window(640, 360)
