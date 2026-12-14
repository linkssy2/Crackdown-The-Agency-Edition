"""GTK 3 launcher. Keep GUI imports out of headless checks."""
import json
import os
import subprocess
import sys
import tempfile
from threading import Thread

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, GLib, Gtk  # noqa: E402


def show(root, options, prefs, saved, prepare, launch, window=None):
    if not Gtk.init_check()[0]:
        raise ValueError("A desktop is required for the launcher. Use --check for headless verification.")
    if window is None:
        window = Gtk.Window()
    window.set_title("Crackdown: The Agency Edition")
    window.set_default_size(900, 540)
    window.connect("destroy", lambda *_: Gtk.main_quit() if Gtk.main_level() else None)
    icon = root / "linux/agency.png"
    if icon.is_file():
        window.set_icon_from_file(str(icon))
    css = Gtk.CssProvider()
    sky = (root / "linux/skyline.svg").as_uri()
    css.load_from_data(("""
        @keyframes pulse { from { text-shadow: 0 3px #0069cb; } to { text-shadow: 0 3px #0069cb, 0 0 15px #5daeff; } }
        #agency { background-color: #061734; color: white;
          background-image: linear-gradient(to right, #040f29 0%%, rgba(4,20,54,.98) 36%%,
            rgba(1,18,48,.62) 54%%, rgba(4,18,43,.03) 82%%), url("%s");
          background-size: cover; background-position: center; border-top: 3px solid #26ceff; }
        #agency label { color: #eff8ff; font: 16px Sans; }
        #agency #title { font: italic 900 43px Sans; color: white; text-shadow: 0 3px #0069cb; animation: pulse 3s ease-in-out infinite alternate; }
        #agency #edition { color: #8deaff; letter-spacing: 4.5px; font: bold 14px Sans; }
        #agency #detail { font: 14px Sans; color: #c5dcff; }
        #agency #ready { color: #88f4ff; font: bold 14px Sans; }
        #agency #warning { color: #ffcd91; font: 14px Sans; }
        #agency button, #agency entry, #agency spinbutton { color: white; background: #0c2d63;
          border: 1px solid #2f69aa; padding: 7px 12px; border-radius: 3px;
          text-shadow: none; box-shadow: none; }
        #agency spinbutton button { padding: 2px 9px; }
        #agency #start { background: linear-gradient(#1578da, #0044b4);
          border: 1px solid #58ddff; padding: 13px; }
        #agency #start label { font: bold 19px Sans; }
        #agency button:hover, #agency #start:hover { background: #0067d5; }
        #agency button:disabled { opacity: 0.52; }
        #agency button:focus, #agency entry:focus { outline: 2px solid white; outline-offset: 2px; }
        #agency #footer { background: rgba(2,12,37,.90); border-top: 1px solid #328ee0; }
        #agency #footer label { color: #a2deff; font: bold 13px Sans; }
    """ % sky).encode())
    Gtk.StyleContext.add_provider_for_screen(Gdk.Screen.get_default(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)

    def box(vertical=True, spacing=10):
        return Gtk.Box(orientation=Gtk.Orientation.VERTICAL if vertical else Gtk.Orientation.HORIZONTAL,
                       spacing=spacing)

    def label(text, name=None):
        item = Gtk.Label(label=text, xalign=0)
        if name:
            item.set_name(name)
        return item

    def button(text, action):
        item = Gtk.Button.new_with_mnemonic(text)
        item.connect("clicked", action)
        return item

    view = box(spacing=0)
    view.set_name("agency")
    window.add(view)
    main = box(spacing=0)
    main.set_margin_start(46)
    main.set_margin_top(30)
    main.set_margin_bottom(22)
    main.set_halign(Gtk.Align.START)
    main.set_valign(Gtk.Align.CENTER)
    view.pack_start(main, True, True, 0)
    main.add(label("CRACKDOWN", "title"))
    main.add(label("THE AGENCY EDITION", "edition"))
    stack = Gtk.Stack()
    stack.set_margin_top(24)
    stack.set_size_request(334, -1)
    main.add(stack)
    footer = box(False)
    footer.set_name("footer")
    view.add(footer)
    version = label("")
    version.set_margin_top(12)
    version.set_margin_bottom(12)
    footer.pack_start(version, True, True, 12)
    footer.pack_end(label("LINUX    /    TU6"), False, False, 20)
    home, settings, files = box(), box(), box()
    for page, key in ((home, "home"), (settings, "settings"), (files, "files")):
        stack.add_named(page, key)
    status = label("", "ready")
    status.set_max_width_chars(38)
    status.set_line_wrap(True)
    status.set_line_wrap_mode(2)
    home.add(status)
    settings.add(label("Settings", "edition"))
    profile = Gtk.SpinButton.new_with_range(1, 8, 1)
    profile.set_value(options.instance)
    row = box(False)
    title = Gtk.Label.new_with_mnemonic("_Profile")
    title.set_mnemonic_widget(profile)
    row.add(title)
    row.pack_end(profile, False, False, 0)
    settings.add(row)
    minimize = Gtk.CheckButton.new_with_mnemonic("_Minimize on play")
    minimize.set_active(saved.get("minimize", True) is True)
    diagnostic = Gtk.CheckButton.new_with_mnemonic("_Save logs for next setup or game only")
    diagnostic.set_active(options.diagnostic)
    settings.add(minimize)
    settings.add(diagnostic)
    settings.add(label("Graphics and audio are in the game menu.", "detail"))
    files.add(label("Installation", "edition"))
    report = label("", "detail")
    report.set_line_wrap(True)
    report.set_line_wrap_mode(2)
    report.set_max_width_chars(38)
    files.add(report)

    def notify(message, ok):
        status.set_name("ready" if ok else "warning")
        status.set_text(message)

    def refresh(*_):
        version.set_text(f"Vulkan    /    Profile {options.instance}")
        try:
            prepare(root, options)
        except (OSError, ValueError) as error:
            report.set_text(str(error))
            notify("Setup required. Check Game files.", False)
            play.set_sensitive(False)
        else:
            report.set_text("Verified game files\n\nTitle Update 6\nFree-For-All Pack\nFour-Play Pack")
            notify("Game files verified", True)
            play.set_sensitive(True)

    def back(*_):
        stack.set_visible_child(home)
        if play.get_sensitive():
            play.grab_focus()

    def apply(*_):
        data = dict(instance=profile.get_value_as_int(), minimize=minimize.get_active())
        path = None
        try:
            with tempfile.NamedTemporaryFile(dir=root, mode="w", delete=False) as file:
                path = file.name
                json.dump(data, file)
            os.replace(file.name, prefs)
        except OSError as error:
            if path:
                try:
                    os.unlink(path)
                except OSError:
                    pass
            back()
            notify(str(error), False)
            return
        options.instance = data["instance"]
        options.diagnostic = diagnostic.get_active()
        refresh()
        back()

    def finish(error):
        stack.set_sensitive(True)
        window.deiconify()
        refresh()
        if error:
            notify(error, False)

    def run():
        try:
            code = launch(root, options)
            error = f"Game exited with code {code}." if code else None
        except (OSError, ValueError) as reason:
            error = str(reason)
        options.diagnostic = False
        GLib.idle_add(finish, error)

    def start(*_):
        diagnostic.set_active(False)
        notify("Playing", True)
        stack.set_sensitive(False)
        if minimize.get_active():
            window.iconify()
        Thread(target=run, daemon=True).start()

    play = button("_Play", start)
    play.set_name("start")
    home.add(play)
    home.add(button("_Game files", lambda *_: stack.set_visible_child(files)))
    home.add(button("_Settings", lambda *_: stack.set_visible_child(settings)))
    home.add(button("_Quit", lambda *_: window.destroy()))
    checker = root / "payload/check_updates.py"
    if checker.is_file():
        def update_finished(message, ok):
            update_status.set_name("ready" if ok else "warning")
            update_status.set_text(message)
            updates.set_sensitive(True)

        def check_updates():
            try:
                result = subprocess.run([sys.executable, "-I", "-B", str(checker)], cwd=root,
                                        capture_output=True, encoding="utf-8", errors="replace", timeout=20)
                message = result.stdout.strip() or result.stderr.strip()
                GLib.idle_add(update_finished, message or "No update information received. Try again.",
                              result.returncode == 0 and bool(message))
            except subprocess.TimeoutExpired:
                GLib.idle_add(update_finished, "The update check timed out. Try again.", False)
            except OSError as error:
                GLib.idle_add(update_finished, str(error), False)

        def start_check(*_):
            updates.set_sensitive(False)
            update_status.set_name("detail")
            update_status.set_text("Checking for updates…")
            update_status.show()
            Thread(target=check_updates, daemon=True).start()

        updates = button("_Check for updates", start_check)
        updates.set_tooltip_text("Check GitHub for a newer version of The Agency Edition")
        update_status = label("", "detail")
        update_status.set_max_width_chars(40)
        update_status.set_line_wrap(True)
        update_status.set_line_wrap_mode(2)
        update_status.set_selectable(True)
        update_status.set_no_show_all(True)
        settings.add(updates)
        settings.add(update_status)
    settings.add(button("_Apply and return", apply))
    backend = root / "payload/setup_backend.py"
    if backend.is_file():
        def prepared(error):
            stack.set_sensitive(True)
            refresh()
            if error:
                report.set_text(error)

        def setup(trace):
            try:
                args = [sys.executable, "-I", "-B", str(backend), "prepare"]
                if trace:
                    args.append("--diagnostic")
                proc = subprocess.Popen(args,
                                        cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                        encoding="utf-8", errors="replace")
                last = "Setup failed. Check the files in assets and try again."
                with proc, proc.stdout:
                    for line in proc.stdout:
                        last = line.strip()
                        GLib.idle_add(report.set_text, last)
                GLib.idle_add(prepared, last if proc.returncode else None)
            except OSError as error:
                GLib.idle_add(prepared, str(error))

        def start_setup(*_):
            stack.set_sensitive(False)
            report.set_text("Checking your disc and packages in assets…")
            trace = options.diagnostic
            options.diagnostic = False
            diagnostic.set_active(False)
            Thread(target=setup, args=(trace,), daemon=True).start()

        files.add(button("_Prepare from assets", start_setup))
    files.add(button("_Refresh", refresh))
    files.add(button("_Back", back))
    stack.set_transition_type(Gtk.StackTransitionType.CROSSFADE)
    stack.set_transition_duration(170)
    window.connect("key-press-event", lambda _, event: back() if event.keyval == Gdk.KEY_Escape else False)
    refresh()
    window.show_all()
    back()
    Gtk.main()
    return 0
