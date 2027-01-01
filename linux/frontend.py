"""GTK 3 launcher. Keep GUI imports out of headless checks."""
import ctypes
from contextlib import ExitStack
from copy import copy
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from threading import Thread

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, GdkPixbuf, GLib, Gtk  # noqa: E402
from launcher import RENDERERS, manage_mod, native_only, native_skip_intro, proton_status  # noqa: E402
from game_files import managed  # noqa: E402
import setup_backend  # noqa: E402
import title_art  # noqa: E402

RENDERER_NAMES = {"vulkan": "Vulkan (native)", "d3d12": "Direct3D 12 (Proton)", "d3d11": "Direct3D 11 (Proton)"}
ASSETS = {"game": "Game disc", "update": "Title Update 6", "build": "Game build"}
DLC = {"dlc1": "Free-For-All Pack", "dlc2": "Four-Play Pack"}
INPUT_STATUS = {"ready": "Verified", "installed": "Installed and verified", "missing": "Missing",
                "invalid": "Invalid", "multiple": "Multiple matches", "damaged": "Needs repair"}


def gamepad(library, window, stack, navigate):
    """Use the packaged SDL2 controller subsystem without owning video or audio."""
    if not library.is_file():
        return
    controllers = 0x2000  # SDL_INIT_GAMECONTROLLER
    try:
        sdl = ctypes.CDLL(str(library))
        sdl.SDL_GameControllerOpen.restype = ctypes.c_void_p
        sdl.SDL_GameControllerGetAxis.restype = ctypes.c_int16
        if sdl.SDL_InitSubSystem(controllers) != 0:
            return
    except (AttributeError, OSError):
        return
    sdl.SDL_GameControllerEventState(0)
    sdl.SDL_JoystickEventState(0)
    pad, timer, previous = None, 0, None
    # SDL_CONTROLLER_BUTTON_A, B, DPAD_UP, DOWN, LEFT, RIGHT
    buttons = ((0, Gdk.KEY_Return), (1, Gdk.KEY_Escape), (11, Gdk.KEY_Up),
               (12, Gdk.KEY_Down), (13, Gdk.KEY_Left), (14, Gdk.KEY_Right))

    def poll():
        nonlocal pad, timer, previous
        sdl.SDL_GameControllerUpdate()
        if pad and not sdl.SDL_GameControllerGetAttached(pad):
            sdl.SDL_GameControllerClose(pad)
            pad = None
        if not pad:
            previous = None
            for index in range(sdl.SDL_NumJoysticks()):
                if sdl.SDL_IsGameController(index):
                    pad = ctypes.c_void_p(sdl.SDL_GameControllerOpen(index))
                    if pad:
                        break
        timer = GLib.timeout_add(25 if pad else 750, poll)
        if pad:
            key = next((key for button, key in buttons if sdl.SDL_GameControllerGetButton(pad, button)), 0)
            if not key:
                x, y = (sdl.SDL_GameControllerGetAxis(pad, axis) for axis in (0, 1))
                if max(abs(x), abs(y)) > (10000 if previous else 18000):
                    if abs(y) >= abs(x):
                        key = Gdk.KEY_Down if y > 0 else Gdk.KEY_Up
                    else:
                        key = Gdk.KEY_Right if x > 0 else Gdk.KEY_Left
            # Require a neutral reading on arrival and release before another activation.
            pressed = key and previous == 0
            previous = key
            if pressed:
                navigate(key, True)
        return False

    def stop(*_):
        nonlocal timer, pad
        if timer:
            GLib.source_remove(timer)
            timer = 0
        if pad:
            sdl.SDL_GameControllerClose(pad)
            pad = None

    def sync(*_):
        stop()
        if window.is_active() and stack.is_sensitive():
            poll()

    window.connect("notify::is-active", sync)
    stack.connect("notify::sensitive", sync)
    window.connect("destroy", stop)
    window.connect("destroy", lambda *_: sdl.SDL_QuitSubSystem(controllers))
    sync()


def title_logo(raw, compact):
    # The original title frame has a black surround. Feather the four edges
    # outside the emblem so the skyline remains visible on either side.
    loader = GdkPixbuf.PixbufLoader.new_with_type("png")
    width = 144 if compact else 416
    loader.set_size(width, width * 9 // 16)
    loader.write(raw)
    loader.close()
    image = loader.get_pixbuf().add_alpha(False, 0, 0, 0)
    width, height = image.get_width(), image.get_height()
    stride = image.get_rowstride()
    pixels = bytearray(image.get_pixels())
    fade = width // 11
    edge = [max(0, min(x, width - 1 - x) - width // 8) * 255 // fade for x in range(width)]
    for y in range(height):
        opacity = min(255, 255 * min(y, height - 1 - y) // fade)
        for x in range(width):
            i = y * stride + 4 * x
            light = max(pixels[i], pixels[i + 1], pixels[i + 2])
            pixels[i + 3] = min(opacity, edge[x], 4 * light)
    result = GdkPixbuf.Pixbuf.new_from_bytes(GLib.Bytes.new(bytes(pixels)), GdkPixbuf.Colorspace.RGB,
                                            True, 8, width, height, stride)
    return result.new_subpixbuf(width // 8, 0, width * 3 // 4, height)


def menu_theme(images, handles):
    # GTK 3 needs file URLs for CSS textures. Keep the verified PNGs in
    # anonymous memory until the style is removed, including across resizes.
    def texture(key):
        file = handles.enter_context(os.fdopen(os.memfd_create("crackdown-menu"), "wb"))
        file.write(images[key])
        file.flush()
        return f'url("file:///proc/self/fd/{file.fileno()}")'

    action = texture("action")
    css = Gtk.CssProvider()
    css.load_from_data(f"""
        #agency.native {{ background-image: linear-gradient(to right, rgba(0,9,38,.16),
          rgba(0,8,30,.60), rgba(0,9,38,.16)), {texture("background")};
          background-size: cover; background-position: center; border: none; }}
        #agency.native button.action, #agency.native #start {{
          background: linear-gradient(145deg, transparent 11px, rgba(0,14,75,.76) 12px) padding-box,
            {action} center / 100% 100% no-repeat border-box;
          padding: 3px 20px; border: 2px solid transparent; transition: none; }}
        #agency.native #home button label {{ color: white; font: 17px Sans;
          text-shadow: 0 1px 2px #00123f; }}
        #agency.native button.action:focus, #agency.native button.action:hover,
        #agency.native #start:focus, #agency.native #start:hover {{
          background: {action} center / 100% 100% no-repeat border-box;
          outline: 2px solid #91eaff; outline-offset: -2px; }}
        #agency.native #home button:focus label, #agency.native #home button:hover label {{
          color: #fff991; font-weight: bold; }}
        #agency.native #footer {{ background: {texture("bar")} center / 100% 100% no-repeat;
          border: none; }}
        #agency.native #footer label {{ color: white; text-shadow: 0 1px 2px #00123f; }}
        #agency.native #footer #tab {{ background: {texture("button")} center / 134% 196% no-repeat;
          padding: 0 30px; font: bold 15px Sans; }}
        #agency.native #subpage {{ background: {texture("header")} left top / 100% 15px no-repeat,
          {texture("footer")} left bottom / 100% 15px no-repeat, rgba(2,12,43,.91); padding: 26px 18px; }}
        #agency.native.compact #subpage {{ padding: 14px 12px; background-size: 100% 8px; }}
        #agency.native.compact #home button {{ padding: 0 14px; }}
        #agency.native.compact #home button label {{ font-size: 15px; }}
        #agency.native #home #ready, #agency.native #home #warning {{ text-shadow: 0 1px 3px black; }}
    """.encode())
    return css


def watch_title(window, assets, compact, apply):
    screen = window.get_screen()
    resources = ExitStack()
    previous = ()
    loading = closed = False

    def ready(stamp, images, logo):
        nonlocal loading, resources, previous
        loading = False
        if closed or stamp != title_art.signature(assets):
            return
        previous = stamp
        with ExitStack() as new:
            if images:
                try:
                    css = menu_theme(images, new)
                    Gtk.StyleContext.add_provider_for_screen(screen, css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION + 1)
                    new.callback(Gtk.StyleContext.remove_provider_for_screen, screen, css)
                except (OSError, AttributeError, GLib.Error):
                    logo = None
                else:
                    resources.close()
                    resources = new.pop_all()
            if not logo:
                resources.close()
            apply(logo)

    def refresh():
        nonlocal loading
        if not loading:
            stamp = title_art.signature(assets)
            if stamp != previous:
                def load():
                    try:
                        images = title_art.artwork(assets)
                        logo = title_logo(images["logo"], compact) if images else None
                    except (OSError, ValueError, KeyError, GLib.Error):
                        images, logo = {}, None
                    GLib.idle_add(ready, stamp, images, logo)
                loading = True
                Thread(target=load, daemon=True).start()
        return True

    def stop(*_):
        nonlocal closed
        closed = True
        GLib.source_remove(timer)
        resources.close()

    timer = GLib.timeout_add_seconds(2, refresh)
    window.connect("destroy", stop)
    refresh()


def show(root, options, prefs, saved, prepare, launch, window=None):
    if not Gtk.init_check()[0]:
        raise ValueError("A desktop is required for the launcher. Use --check for headless verification.")
    if window is None:
        window = Gtk.Window()
    window.set_title("Crackdown: The Agency Edition")
    display = window.get_display()
    monitor = display.get_primary_monitor() or display.get_monitor(0)
    area = monitor.get_workarea()
    # GDK work areas already use logical pixels. Leave room for window decorations.
    width, height = min(900, area.width - 24), min(540, area.height - 48)
    window.set_default_size(width, height)
    compact = height < 500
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
        #agency button:focus, #agency entry:focus, #agency checkbutton:focus, #agency spinbutton:focus {
          outline: 2px solid white; outline-offset: -2px; }
        #agency spinbutton:focus entry, #agency spinbutton entry:focus { box-shadow: inset 0 0 0 2px white; }
        #agency #footer { background: rgba(2,12,37,.90); border-top: 1px solid #328ee0; }
        #agency #footer label { color: #a2deff; font: bold 13px Sans; }
        #agency.compact button, #agency.compact #start { padding: 4px 12px; }
        #agency.compact spinbutton { padding: 0; }
        #agency.compact entry { padding: 0 7px; }
    """ % sky).encode())
    gtk = window.get_settings()
    contrast = "highcontrast" in gtk.get_property("gtk-theme-name").lower()
    motion = gtk.get_property("gtk-enable-animations")
    if not contrast:
        Gtk.StyleContext.add_provider_for_screen(window.get_screen(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)
        window.connect("destroy", lambda *_: Gtk.StyleContext.remove_provider_for_screen(window.get_screen(), css))

    def box(vertical=True, spacing=5 if compact else 10):
        return Gtk.Box(orientation=Gtk.Orientation.VERTICAL if vertical else Gtk.Orientation.HORIZONTAL,
                       spacing=spacing)

    def label(text, name=None):
        item = Gtk.Label(label=text, xalign=0)
        if name:
            item.set_name(name)
        return item

    def button(text, action):
        item = Gtk.Button.new_with_mnemonic(text)
        item.get_style_context().add_class("action")
        item.connect("clicked", action)
        return item

    view = box(spacing=0)
    view.set_name("agency")
    if compact:
        view.get_style_context().add_class("compact")
    window.add(view)
    scroll = Gtk.ScrolledWindow()
    view.pack_start(scroll, True, True, 0)
    main = box(spacing=0)
    main.set_margin_start(20 if compact else 46)
    main.set_margin_top(6 if compact else 30)
    main.set_margin_bottom(6 if compact else 22)
    main.set_halign(Gtk.Align.START)
    main.set_valign(Gtk.Align.CENTER)
    scroll.add(main)
    home, settings, files, mods, dlc = box(), box(), box(), box(), box()
    if compact:
        settings.set_spacing(2)
    # On short screens the Settings and Installation headings replace the masthead.
    heading = home if compact else main
    title_text = label("CRACKDOWN", "title")
    edition = label("THE AGENCY EDITION", "edition")
    heading.add(title_text)
    heading.add(edition)
    logo = Gtk.Image()
    logo.set_no_show_all(True)
    logo.get_accessible().set_name("Crackdown: The Agency Edition")
    home.add(logo)
    home.set_name("home")
    stack = Gtk.Stack()
    stack.set_margin_top(0 if compact else 24)
    # A long error should scroll its own page, without stretching the others.
    stack.set_vhomogeneous(False)
    stack.set_size_request(334, -1 if compact else 290)
    main.add(stack)
    footer = box(False)
    footer.set_name("footer")
    view.add(footer)
    version = label("")
    version.set_margin_top(4 if compact else 12)
    version.set_margin_bottom(4 if compact else 12)
    footer.pack_start(version, True, True, 12)
    tab = label("", "tab")
    tab.set_no_show_all(True)
    footer.set_center_widget(tab)
    footer.pack_end(label("LINUX    /    TU6"), False, False, 20)
    for page, key in ((home, "home"), (settings, "settings"), (files, "files"), (mods, "mods"), (dlc, "dlc")):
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
    title = Gtk.Label.new_with_mnemonic("Sa_ve slot   ← →")
    title.set_mnemonic_widget(profile)
    row.add(title)
    row.pack_end(profile, False, False, 0)
    settings.add(row)
    minimize = Gtk.CheckButton.new_with_mnemonic("_Minimize on play")
    minimize.set_active(saved.get("minimize", True) is True)
    skip_intro = Gtk.CheckButton.new_with_mnemonic("Skip _intro")
    skip_intro.set_tooltip_text("Go straight to the main menu when the game starts.")
    committed_skip = saved.get("skip_intro")
    if committed_skip is None:
        committed_skip = native_skip_intro(root)
    skip_intro.set_active(committed_skip)
    diagnostic = Gtk.CheckButton.new_with_mnemonic("_Save logs for next setup or game only")
    diagnostic.set_active(options.diagnostic)
    behavior = box(False, 16)
    behavior.add(minimize)
    behavior.add(skip_intro)
    settings.add(behavior)
    settings.add(diagnostic)
    selected = getattr(options, "renderer", "vulkan")

    def change_renderer(step):
        nonlocal selected
        selected = RENDERERS[(RENDERERS.index(selected) + step) % len(RENDERERS)]
        renderer_button.set_label(f"_Renderer   {RENDERER_NAMES[selected]}   ← →")

    renderer_button = button("", lambda *_: change_renderer(1))
    change_renderer(0)
    if not native_only():
        settings.add(renderer_button)
    files.add(label("Installation", "edition"))
    report = label("", "detail")
    report.set_line_wrap(True)
    report.set_line_wrap_mode(2)
    report.set_max_width_chars(38)
    files.add(report)

    def notify(message, ok):
        status.set_name("ready" if ok else "warning")
        status.set_text(message)

    backend = root / "payload/setup_backend.py"
    installed = scanning = files_from_play = False
    revision = 0

    def refresh(*_, inspect_assets=False, game_error=None):
        nonlocal revision, installed, scanning
        run_options = copy(options)
        renderer = getattr(run_options, "renderer", "vulkan")
        native = renderer == "vulkan"
        if inspect_assets and scanning:
            return
        revision += 1
        current = revision
        scanning = inspect_assets and native and prepare_button is not None
        full_scan = scanning
        version.set_text(RENDERER_NAMES[renderer])
        installed = False
        play.set_label("_Install" if native and prepare_button else "_Play")
        play.set_sensitive(native and prepare_button is not None)
        notify("Checking installation…", True)
        if prepare_button:
            prepare_button.set_sensitive(False)
        refresh_button.set_sensitive(not scanning)
        rows = {}

        def report_rows(key=None, state=None):
            if current != revision:
                return
            if key:
                rows[key] = state
            lines = [f"{name} — {INPUT_STATUS[rows[k]] if k in rows else 'Checking…'}"
                     for k, name in ASSETS.items()]
            report.set_text("\n".join(lines))

        if full_scan:
            report_rows()

        def checked(ready, detail, inputs):
            nonlocal installed, scanning
            if current != revision:
                return
            installed = ready
            scanning = False
            refresh_button.set_sensitive(True)
            play.set_label("_Play" if ready or not native or not prepare_button else "_Install")
            play.set_sensitive(ready or (native and prepare_button is not None))
            if native:
                message = "Game files verified" if ready else "Installation required."
                notify(message, ready)
                if inputs:
                    rows.update(inputs)
                    report_rows()
                    valid = all(inputs[k] in ("ready", "installed") for k in ASSETS if k != "build")
                    prepare_button.set_sensitive(valid)
                    if not valid:
                        folder = prefs.parent / "assets" if prefs.parent != root else "assets"
                        detail = f"Put your disc and Title Update 6 in {folder}, then refresh. TU6 can be a loose file, ZIP or RAR. DLC is optional."
                    if detail:
                        report.set_text(report.get_text() + "\n" + detail)
                else:
                    report.set_text(detail or message)
            else:
                report.set_text(detail)
                notify("Proton uses Windows saves and settings." if ready else "Check the Windows companion in Game files.", ready)
            if game_error:
                notify(game_error, False)

        def check():
            inputs = None
            ready = False
            detail = ""
            try:
                if full_scan:
                    inputs = setup_backend.scan_assets(root, lambda k, s: GLib.idle_add(report_rows, k, s))
                    built = all(inputs[k] in ("ready", "installed") for k in ASSETS)
                else:
                    built = native_only() or not native or not backend.is_file() or setup_backend.prepared_build(root)
                if built:
                    result = prepare(root, run_options)
                    ready = True
                    if not native:
                        detail = proton_status(result[0])
            except (OSError, ValueError) as error:
                detail = str(error)
            GLib.idle_add(checked, ready, detail, inputs)

        Thread(target=check, daemon=True).start()

    def open_files(origin):
        nonlocal files_from_play
        if stack.get_visible_child() != files:
            files_from_play = origin == play
        stack.set_visible_child(files)
        refresh(inspect_assets=True)

    def back(*_):
        nonlocal selected
        page = stack.get_visible_child()
        stack.set_visible_child(home)
        if page == settings:
            selected = getattr(options, "renderer", "vulkan")
            skip_intro.set_active(committed_skip)
            change_renderer(0)
            settings_button.grab_focus()
        elif page == mods:
            mods_button.grab_focus()
        elif page == dlc:
            dlc_button.grab_focus()
        elif (page == files and not files_from_play) or not play.get_sensitive():
            files_button.grab_focus()
        else:
            play.grab_focus()

    def apply(*_):
        nonlocal committed_skip
        data = dict(instance=profile.get_value_as_int(), minimize=minimize.get_active(),
                    skip_intro=skip_intro.get_active(), renderer=selected)
        path = None
        try:
            prefs.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=prefs.parent, mode="w", delete=False) as file:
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
        options.skip_intro = committed_skip = data["skip_intro"]
        options.renderer = data["renderer"]
        options.diagnostic = diagnostic.get_active()
        refresh()
        back()

    def finish(error):
        stack.set_sensitive(True)
        window.deiconify()
        refresh(game_error=error)
        back()

    def run():
        try:
            code = launch(root, options)
            error = f"Game exited with code {code}." if code else None
        except (OSError, ValueError) as reason:
            error = str(reason)
        options.diagnostic = False
        GLib.idle_add(finish, error)

    def start(*_):
        if not installed:
            if getattr(options, "renderer", "vulkan") == "vulkan":
                open_files(play)
            return
        diagnostic.set_active(False)
        notify("Playing", True)
        stack.set_sensitive(False)
        if minimize.get_active():
            window.iconify()
        Thread(target=run, daemon=True).start()

    mod_actions = {"available": ("_Download and install", "install"), "repair": ("_Reinstall", "install"),
                   "enabled": ("_Disable", "disable"), "disabled": ("_Enable", "enable")}
    mod_action = None
    addon_busy = False

    def mod_finished(state, detail):
        nonlocal addon_busy, mod_action
        addon_busy = False
        text, mod_action = mod_actions.get(state, ("_Retry", "status"))
        mod_button.set_label(text)
        mod_button.set_visible(state != "unavailable")
        mod_status.set_name("warning" if state in ("error", "unavailable") else "ready")
        mod_status.set_text(detail)
        stack.set_sensitive(True)
        (mod_button if mod_button.get_visible() else mod_back).grab_focus()

    def change_mod(action):
        nonlocal addon_busy
        if addon_busy or not stack.is_sensitive():
            return
        addon_busy = True
        stack.set_visible_child(mods)
        stack.set_sensitive(False)
        mod_status.set_name("detail")
        mod_status.set_text("Checking Judge Dredd…")

        def progress(value, message):
            GLib.idle_add(mod_status.set_text, f"{value:.0%}  {message}")

        def work():
            try:
                result = manage_mod(root, options, action, progress)
                state, detail = result.split("|", 1)
            except ValueError as error:
                state, detail = "error", str(error)
            except (ImportError, OSError, RuntimeError):
                state, detail = "error", "Check your connection, disk space and installation files."
            GLib.idle_add(mod_finished, state, detail)

        Thread(target=work, daemon=True).start()

    updating = False
    window.connect("delete-event", lambda *_: addon_busy or updating)
    mods.add(label("Mods", "edition"))
    mods.add(label("Judge Dredd"))
    mods.add(label("Campaign  /  Five Agent stages", "detail"))
    mod_status = label("", "detail")
    mod_status.set_max_width_chars(38)
    mod_status.set_line_wrap(True)
    mod_status.set_line_wrap_mode(2)
    mods.add(mod_status)
    mod_button = button("_Download and install", lambda *_: change_mod(mod_action))
    mods.add(mod_button)
    mod_back = button("_Main menu", back)
    mods.add(mod_back)

    dlc.add(label("Optional DLC", "edition"))
    dlc_status = label("", "detail")
    dlc_status.set_line_wrap(True)
    dlc_status.set_line_wrap_mode(2)
    dlc_status.set_max_width_chars(38)
    dlc.add(dlc_status)
    dlc_controls = {}
    dlc_states = {}

    def change_dlc(key=None):
        nonlocal addon_busy
        if addon_busy or not stack.is_sensitive():
            return
        stack.set_visible_child(dlc)
        state = dlc_states.get(key)
        source = None
        if state in ("missing", "invalid", "multiple"):
            picker = Gtk.FileChooserDialog(title="Select " + DLC[key], transient_for=window,
                                           action=Gtk.FileChooserAction.OPEN)
            picker.add_buttons("_Cancel", Gtk.ResponseType.CANCEL, "_Install", Gtk.ResponseType.OK)
            try:
                if picker.run() != Gtk.ResponseType.OK or not picker.get_filename():
                    return
                source = Path(picker.get_filename())
            finally:
                picker.destroy()
        addon_busy = True
        stack.set_sensitive(False)
        dlc_status.set_text("Checking DLC…")

        def finished(states, message):
            nonlocal addon_busy, dlc_states
            addon_busy = False
            dlc_states = states
            rows = []
            for pack, control in dlc_controls.items():
                status = states.get(pack)
                control.set_sensitive(status is not None)
                if status:
                    rows.append(f"{DLC[pack]} — {INPUT_STATUS[status]}")
                    action = {"ready": "Install", "installed": "Verify", "damaged": "Repair"}.get(status, "Choose")
                    control.set_label(f"{action} {DLC[pack]}" + ("…" if action == "Choose" else ""))
            if message:
                rows.append(message)
            dlc_status.set_text("\n".join(rows))
            stack.set_sensitive(True)
            (dlc_controls[key or "dlc1"] if states else dlc_back).grab_focus()

        def progress(line):
            GLib.idle_add(dlc_status.set_text, line.split(" ", 2)[-1] if line.startswith("progress ") else line)

        def work():
            if getattr(options, "renderer", "vulkan") != "vulkan":
                GLib.idle_add(finished, {}, "For Proton, open DLC in the Windows companion launcher.")
                return
            message = ""
            try:
                if key:
                    with setup_backend.exclusive(root):
                        if state == "installed":
                            setup_backend.verify_dlc(root, key, progress)
                        else:
                            setup_backend.install_dlc(root, key, source, progress)
            except (ImportError, OSError, ValueError, RuntimeError) as error:
                message = str(error)
            try:
                states = setup_backend.scan_dlc(root)
            except (ImportError, OSError, ValueError, RuntimeError) as error:
                states, message = {}, message or str(error)
            GLib.idle_add(finished, states, message)

        Thread(target=work, daemon=True).start()

    for pack, name in DLC.items():
        dlc_controls[pack] = button(name, lambda _, key=pack: change_dlc(key))
        dlc.add(dlc_controls[pack])
    dlc.add(button("_Rescan DLC", lambda *_: change_dlc()))
    dlc_back = button("_Return", back)
    dlc.add(dlc_back)

    play = button("_Play", start)
    play.set_name("start")
    home.add(play)
    files_button = button("_Game files", open_files)
    dlc_button = button("_DLC", lambda *_: change_dlc())
    mods_button = button("_Mods", lambda *_: change_mod("status"))
    settings_button = button("_Settings", lambda *_: stack.set_visible_child(settings))
    home.add(files_button)
    if backend.is_file():
        home.add(dlc_button)
    home.add(mods_button)
    home.add(settings_button)
    home.add(button("_Quit", lambda *_: window.destroy()))

    def run_helper(args, status_label, finished):
        try:
            last = ""
            with subprocess.Popen([sys.executable, "-I", "-B", *args], cwd=root, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, encoding="utf-8", errors="replace") as proc:
                for line in proc.stdout:
                    last = line.strip()
                    step = re.fullmatch(r"progress (0(?:\.\d+)?|1(?:\.0+)?) (.+)", last)
                    message = f"{float(step[1]):.0%}  {step[2]}" if step else last
                    GLib.idle_add(status_label.set_text, message)
            GLib.idle_add(finished, last, proc.returncode == 0)
        except OSError as error:
            GLib.idle_add(finished, str(error), False)

    checker = root / "payload/check_updates.py"
    if managed():
        settings.add(label("Updates via RecompLauncher", "detail"))
    elif checker.is_file():
        update_tag = None

        def update_finished(message, ok):
            nonlocal update_tag
            match = re.fullmatch(r"update\|(v?[0-9]{1,6}(?:\.[0-9]{1,6}){1,2})(?:\|([^|]+))?", message) if ok and not native_only() else None
            update_tag = match.group(1) if match else None
            if update_tag:
                message = ((match[2] + " " if match[2] else "") + "Close the game first. Reuses unchanged files and removes obsolete package files. "
                           "Keeps saves, settings, mods and assets. Run Prepare from assets if prompted.")
            updates.set_label(f"_Install {update_tag} and close launcher" if update_tag else "_Check for updates")
            updates.set_tooltip_text(message if update_tag else "Check GitHub and GitLab for a newer version of The Agency Edition")
            update_status.set_name("ready" if ok else "warning")
            page = re.fullmatch(
                r"Replace the AppImage with (v[0-9.]+) from (https://(?:github\.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag"
                r"|gitlab\.com/linkssy4/crackdown-the-agency-edition/-/releases)/\1)(.*)", message) if ok else None
            if page:
                update_status.set_markup(f'Replace the AppImage from <a href="{page[2]}">release {page[1]}</a>.'
                                         + GLib.markup_escape_text(page[3]))
            else:
                update_status.set_text(message)
            updates.set_sensitive(True)

        def installed_update(message, ok):
            nonlocal updating
            updating = False
            if not ok:
                stack.set_sensitive(True)
                update_finished(message or "Update failed. Please try again.", False)
                updates.grab_focus()
                return
            dialog = Gtk.MessageDialog(transient_for=window, modal=True, message_type=Gtk.MessageType.INFO,
                                       buttons=Gtk.ButtonsType.CLOSE, text=message or "Update installed.")
            dialog.format_secondary_text("Reopen the launcher to use the new version. Run Prepare from assets if prompted.")
            dialog.run()
            dialog.destroy()
            window.destroy()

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
            nonlocal updating
            if not updates.is_sensitive():
                return
            updates.set_sensitive(False)
            update_status.set_name("detail")
            update_status.show()
            if update_tag:
                if scanning:
                    update_status.set_text("Wait for the game file check to finish before updating.")
                    updates.set_sensitive(True)
                    return
                updating = True
                stack.set_sensitive(False)
                update_status.set_text("Checking installed files…")
                args = [str(checker.with_name("incremental.py")), "--install", update_tag]
                Thread(target=run_helper, args=(args, update_status, installed_update), daemon=True).start()
                return
            update_status.set_text("Checking for updates…")
            Thread(target=check_updates, daemon=True).start()

        updates = button("_Check for updates", start_check)
        updates.set_tooltip_text("Check GitHub and GitLab for a newer version of The Agency Edition")
        update_status = label("", "detail")
        update_status.set_max_width_chars(40)
        update_status.set_line_wrap(True)
        update_status.set_line_wrap_mode(2)
        update_status.set_selectable(True)
        update_status.set_no_show_all(True)
        settings.add(updates)
        settings.add(update_status)
    settings.add(button("_Apply and return", apply))
    prepare_button = None
    if backend.is_file():
        def prepared(message, ok):
            stack.set_sensitive(True)
            if not ok:
                report.set_text(message or "Setup failed. Check the files in assets and try again.")
                prepare_button.set_sensitive(False)
                refresh_button.grab_focus()
            else:
                refresh()
                back()

        def start_setup(*_):
            if not prepare_button.is_sensitive() or getattr(options, "renderer", "vulkan") != "vulkan":
                return
            stack.set_sensitive(False)
            report.set_text("Checking your disc and Title Update 6 in assets…")
            args = [str(backend), "prepare"]
            if options.diagnostic:
                args.append("--diagnostic")
            options.diagnostic = False
            diagnostic.set_active(False)
            Thread(target=run_helper, args=(args, report, prepared), daemon=True).start()

        prepare_button = button("_Prepare from assets", start_setup)
        files.add(prepare_button)
    refresh_button = button("_Refresh", open_files)
    files.add(refresh_button)
    files.add(button("_Back", back))
    if motion:
        stack.set_transition_type(Gtk.StackTransitionType.CROSSFADE)
    stack.set_transition_duration(170)
    last = None

    confirm = (Gdk.KEY_Return, Gdk.KEY_KP_Enter, Gdk.KEY_space)
    held = set()

    def navigate(key, pad=False):
        nonlocal last
        if key in confirm:
            key = Gdk.KEY_Return
        arrows = (Gdk.KEY_Up, Gdk.KEY_Down, Gdk.KEY_Left, Gdk.KEY_Right)
        if key not in (*arrows, Gdk.KEY_Return, Gdk.KEY_Escape):
            return False
        # Steam Input may emit a keyboard binding for the same physical press.
        now = GLib.get_monotonic_time()
        if not stack.is_sensitive() or (last and last[:2] == (key, not pad) and now - last[2] < 120000):
            return True
        last = key, pad, now
        window.set_focus_visible(True)
        page = stack.get_visible_child()
        focus = window.get_focus()
        if key == Gdk.KEY_Escape:
            if page != home:
                back()
        elif focus == profile and key in (Gdk.KEY_Left, Gdk.KEY_Right):
            profile.set_value(profile.get_value() + (1 if key == Gdk.KEY_Right else -1))
        elif focus == renderer_button and key in (Gdk.KEY_Left, Gdk.KEY_Right):
            change_renderer(1 if key == Gdk.KEY_Right else -1)
        elif key == Gdk.KEY_Return and isinstance(focus, Gtk.Button) and focus.is_sensitive():
            focus.clicked()
        else:
            # Skip disabled actions and selectable status text. The viewport follows focus.
            controls = [item for item in page.get_children() if isinstance(item, Gtk.Button) and item.is_sensitive()]
            if page == settings:
                controls[:0] = [profile, minimize, skip_intro]
            step = -1 if key in (Gdk.KEY_Up, Gdk.KEY_Left) else 1
            index = controls.index(focus) + step if focus in controls else 0
            controls[index % len(controls)].grab_focus()
        return True

    def key_press(_, event):
        if event.state & Gtk.accelerator_get_default_mod_mask():
            return False
        if event.keyval in confirm:
            if event.keyval in held:
                return True
            held.add(event.keyval)
        return navigate(event.keyval)

    window.connect("key-press-event", key_press)
    window.connect("key-release-event", lambda _, event: held.discard(event.keyval))
    window.connect("focus-out-event", lambda *_: held.clear())
    gamepad(root / "lib/libSDL2-2.0.so.0", window, stack, navigate)
    refresh()
    window.show_all()
    back()
    window.set_focus_visible(True)
    if not contrast:
        def title_page(*_):
            page = stack.get_visible_child_name()
            tab.set_text({"home": "Main Menu", "mods": "Mods", "dlc": "DLC", "files": "Game Files", "settings": "Settings"}[page])
            stack.set_name("subpage" if page != "home" else "actions")

        def title_changed(pixels):
            native = pixels is not None
            style = view.get_style_context()
            (style.add_class if native else style.remove_class)("native")
            title_text.set_visible(not native)
            edition.set_visible(not native)
            logo.set_from_pixbuf(pixels)
            logo.set_visible(native)
            tab.set_visible(native)
            main.set_halign(Gtk.Align.CENTER if native else Gtk.Align.START)
            main.set_margin_start(0 if native else 20 if compact else 46)
            main.set_margin_top(0 if native else 6 if compact else 30)
            main.set_margin_bottom(6 if native or compact else 22)
            stack.set_margin_top(0 if native or compact else 24)
            stack.set_hhomogeneous(not native)
            stack.set_size_request(260 if native else 334, -1 if native or compact else 290)
            home.set_spacing((3 if compact else 5) if native else (5 if compact else 10))
            status.set_xalign(.5 if native else 0)
            for item in home.get_children():
                if isinstance(item, Gtk.Button):
                    item.set_halign(Gtk.Align.CENTER if native else Gtk.Align.FILL)
                    item.set_size_request(260 if native else -1, -1)
                    item.get_child().set_xalign(0 if native else .5)

        title_page()
        stack.connect("notify::visible-child-name", title_page)
        watch_title(window, prefs.parent / "assets", compact, title_changed)
    Gtk.main()
    return 0
