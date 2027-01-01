using System;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace PacificCity
{
    internal static class LauncherTests
    {
        static void Check(bool ok, string error)
        {
            if (!ok) throw new InvalidOperationException(error);
        }

        static void Render(Launcher ui, string file)
        {
            var surface = ui.Find<Grid>("Surface");
            surface.Measure(new Size(1200,704));
            surface.Arrange(new Rect(0,0,1200,704));
            surface.UpdateLayout();
            var frame = new RenderTargetBitmap(1200,704,96,96,PixelFormats.Pbgra32);
            frame.Render(surface);
            var png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(frame));
            using (var output = File.Create(file)) png.Save(output);
        }

        static void UpdateFixture(Launcher ui, string root)
        {
            var helper = Runtime.UpdateStart(root).FileName;
            var button = ui.Find<Button>("CheckUpdates");
            var label = ui.Find<TextBlock>("UpdateCaption");
            var result = ui.Find<TextBox>("UpdateResult");
            var window = ui.Window;
            string[] host = { "Crackdown.exe", "avcodec-62.dll", "avutil-60.dll", "swresample-6.dll", "dxcompiler.dll", "dxil.dll" };
            Directory.CreateDirectory(Path.GetDirectoryName(helper));
            try
            {
                File.Copy(typeof(LauncherTests).Assembly.Location, helper);
                foreach (string file in host) File.WriteAllText(Path.Combine(root, "game", file), "fixture");
                window.Dispatcher.Invoke(DispatcherPriority.Background, new Action(() => ui.Navigate("Files")));
                var timeoutScan = DateTime.UtcNow.AddSeconds(10);
                while (!ui.Find<Button>("Refresh").IsEnabled)
                {
                    Check(DateTime.UtcNow < timeoutScan, "setup scan timed out");
                    window.Dispatcher.Invoke(DispatcherPriority.Background, new Action(() => { }));
                    System.Threading.Thread.Sleep(5);
                }
                Check(ui.Find<Button>("Prepare").IsEnabled && ui.Find<StackPanel>("Packages").Children.Count == 2,
                    "game and TU6 alone must enable setup");
                ui.Navigate("Options");
                foreach (string bad in new[] { "", "v1.2 --wait-pid 3", "0.1.4\n", "1/2" })
                {
                    bool rejected = false;
                    try { Runtime.InstallUpdateStart(root, bad); }
                    catch (InvalidDataException) { rejected = true; }
                    Check(rejected, "unexpected update tag accepted");
                }
                Action click = () =>
                {
                    window.Dispatcher.Invoke(DispatcherPriority.Background, new Action(() =>
                    {
                        button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                        if (window.IsEnabled) return;
                        ui.Navigate("Home");
                        window.Close();
                        Check(window.IsVisible && button.IsVisible, "update allowed navigation or premature close");
                    }));
                    var timeout = DateTime.UtcNow.AddSeconds(10);
                    while (window.IsVisible && !button.IsEnabled)
                    {
                        Check(DateTime.UtcNow < timeout, "update helper timed out");
                        window.Dispatcher.Invoke(DispatcherPriority.Background, new Action(() => { }));
                        System.Threading.Thread.Sleep(5);
                    }
                };
                click();
                window.UpdateLayout();
                Check(window.IsVisible && label.Text == "Install v0.1.4 and restart launcher" &&
                    result.Text.Contains("saves, settings, mods and assets"), "update check started an install or omitted confirmation");
                Check(result.ExtentHeight <= result.ViewportHeight, "update confirmation clipped");
                click();
                Check(window.IsVisible && window.IsEnabled && result.Text == "Download failed" &&
                    label.Text == "Check for updates", "failed update did not return to Settings");
                File.WriteAllText(Path.Combine(root, "allow-restart"), "");
                click();
                click();
                Check(!window.IsVisible, "launcher did not close after successful update handoff");
            }
            finally
            {
                File.Delete(Path.Combine(root, "allow-restart"));
                File.Delete(helper);
                foreach (string file in host) File.Delete(Path.Combine(root, "game", file));
                foreach (string sub in new[] { @"support\payload\python", @"support\payload", "support" })
                    Directory.Delete(Path.Combine(root, sub));
            }
        }

        static int ControllerFixture()
        {
            Runtime.AssumeGameClosed = true;
            var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
            string root = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "controller-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(Path.Combine(root, "game"));
            Directory.CreateDirectory(Path.Combine(root, "assets"));
            Directory.CreateDirectory(Path.Combine(root, "mods"));
            var ui = new Launcher(root);
            try
            {
                var window = ui.Window;
                window.ShowActivated = false;
                window.ShowInTaskbar = false;
                window.Opacity = 0;
                window.Show();
                window.UpdateLayout();
                var install = ui.Find<Button>("Play");
                Check(install.IsEnabled && (string)install.Content == "Install" && !ui.Find<Button>("Files").IsVisible &&
                    !ui.Find<Button>("Log").IsVisible, "unexpected fixture state");
                var updates = ui.Find<Button>("CheckUpdates");
                var prepare = ui.Find<Button>("Prepare");
                prepare.IsEnabled = false;
                updates.IsEnabled = false;
                FocusManager.SetFocusedElement(window, install);
                Action<string> focus = name =>
                    Check(FocusManager.GetFocusedElement(window) == ui.Find<Control>(name), "expected focus on " + name);
                Action<int> press = value =>
                {
                    ui.ControllerInput(0, 0, 0);
                    ui.ControllerInput(value, 0, 0);
                    window.UpdateLayout();
                };
                const int A = 0x1000, B = 0x2000;
                ui.ControllerInput(A, 0, 0);
                focus("Play");
                press(2);
                focus("Options");
                ui.ControllerInput(2, 0, 0);
                focus("Options");
                press(A);
                Check(ui.DuplicateInput(Key.Space, false) && ui.DuplicateInput(Key.Space, false, true),
                    "duplicate keyboard activation");
                focus("Back");
                ui.Find<CheckBox>("Quiet").IsEnabled = false;
                press(2);
                focus("MinimizeOnPlay");
                press(2);
                focus("SkipIntro");
                var intro = ui.Find<CheckBox>("SkipIntro");
                Check(intro.IsChecked == true && intro.IsTabStop && intro.Focusable, "initial intro switch");
                press(A);
                ui.ControllerInput(A, 0, 0);
                Check(intro.IsChecked == false && Runtime.SkipIntroPreference(root) == false,
                    "intro switch must toggle once and persist on controller activation");
                press(2);
                focus("Diagnostic");
                press(A);
                ui.ControllerInput(A, 0, 0);
                Check(ui.Find<CheckBox>("Diagnostic").IsChecked == true &&
                    ui.Find<TextBlock>("Status").Text == "Setup required", "diagnostics toggle or held input");
                press(2);
                focus("Folder");
                updates.IsEnabled = true;
                press(1);
                focus("CheckUpdates");
                press(B);
                focus("Options");
                press(2);
                focus("Mods");
                press(A);
                focus("Back");
                var mod = ui.Find<Button>("ModAction");
                Check((string)ui.Find<Button>("Folder").ToolTip == Path.Combine(root, "mods"), "Open folder on Mods");
                Check(ui.Find<TextBlock>("Heading").Text == "Mods" && ui.Find<TextBlock>("ModState").Text == "Unavailable"
                    && !mod.IsEnabled && !install.IsDefault, "missing mods helper must not enable installation");
                press(2);
                focus("Folder");
                press(1);
                focus("Back");
                ui.ApplyModStatus("available|Ready to download.");
                Check(mod.IsTabStop && mod.Focusable && ui.Find<Button>("Back").PredictFocus(FocusNavigationDirection.Down) == mod,
                    "Mods must be reachable by keyboard");
                press(2);
                focus("ModAction");
                press(A);
                focus("Back");
                Check(!mod.IsEnabled && ui.Find<TextBlock>("ModState").Text == "Unavailable",
                    "a missing helper left a stale install action");
                press(B);
                focus("Mods");
                Check(install.IsDefault, "Play stopped being the default");
                press(2);
                focus("Dlc");
                press(A);
                focus("Back");
                Check(ui.Find<TextBlock>("DlcMessage").Text.Contains("Title Update 6") &&
                    !ui.Find<Button>("Dlc1").IsEnabled && !ui.Find<Button>("Dlc2").IsEnabled,
                    "DLC offered before base setup");
                press(B);
                focus("Dlc");
                press(1);
                focus("Mods");
                press(1);
                focus("Options");
                ui.ControllerInput(0, 0, 0);
                ui.ControllerInput(0, 0, 32767);
                focus("Play");
                ui.ControllerInput(0, 0, 12000);
                ui.ControllerInput(0, 0, 32767);
                focus("Play");
                press(A);
                focus("Back");
                Check(ui.Find<TextBlock>("Heading").Text == "Install game" && !prepare.IsEnabled,
                    "Install opens setup without starting preparation");
                prepare.IsEnabled = false;
                press(2);
                focus("Refresh");
                prepare.IsEnabled = true;
                press(4);
                focus("Prepare");
                press(8);
                focus("Refresh");
                press(B);
                focus("Play");
                press(1);
                focus("Close");
                press(1);
                focus("Minimize");
                press(1);
                focus("Folder");
                Check(!ui.DuplicateInput(Key.Return, false) && ui.DuplicateInput(Key.Return, true) &&
                    ui.DuplicateInput(Key.Return, false, true) && !ui.DuplicateInput(Key.Return, false),
                    "keyboard-first activation");
                Check(!Directory.EnumerateFileSystemEntries(Path.Combine(root, "game")).Any(), "unexpected game data");
                UpdateFixture(ui, root);
                Console.WriteLine("PASS isolated launcher navigation, Mods, keyboard focus, neutral and hold, toggles, Back, inactive actions, duplicate input, update confirmation, retry and restart.");
                return 0;
            }
            finally
            {
                if (ui.Window.IsVisible) ui.Window.Close();
                app.Shutdown();
                if (Directory.Exists(Path.Combine(root, "launcher")))
                {
                    File.Delete(Runtime.PreferencesPath(root));
                    Directory.Delete(Path.Combine(root, "launcher"));
                }
                Directory.Delete(Path.Combine(root, "game"));
                Directory.Delete(Path.Combine(root, "assets"));
                Directory.Delete(Path.Combine(root, "mods"));
                Directory.Delete(root);
            }
        }

        static void ModPreviews(Launcher ui, string previews)
        {
            var choices = ui.Find<StackPanel>("Choices").Children.Cast<Button>();
            Check(choices.Select(b => b.Name).SequenceEqual(new[] { "Play", "Files", "Options", "Mods", "Dlc" }),
                "unexpected portable menu");
            var files = ui.Find<Button>("Files");
            var surface = ui.Find<Grid>("Surface");
            var mods = ui.Find<Button>("Mods");
            var dlc = ui.Find<Button>("Dlc");
            var action = ui.Find<Button>("ModAction");
            var play = ui.Find<Button>("Play");
            var status = ui.Find<TextBlock>("Status");
            // Preview an installed menu without creating a game or a ready marker in the fixture.
            files.Visibility = Visibility.Visible;
            play.Content = "Play";
            play.Tag = "\uE768";
            status.Text = "Ready to play";
            Render(ui, Path.Combine(previews, "portable-menu.png"));
            Check(play.TranslatePoint(new Point(0, 0), surface).Y > 318 &&
                dlc.TranslatePoint(new Point(0, dlc.ActualHeight), surface).Y < 637, "menu choices overlap the title or footer");
            var development = new Launcher(Directory.GetCurrentDirectory());
            var textures = System.Threading.Tasks.Task.Run(() =>
                development.ReadTitle(Path.Combine(Directory.GetCurrentDirectory(), "assets"))).GetAwaiter().GetResult();
            development.Window.Close();
            Check(textures != null && textures.Values.All(t => t.IsFrozen), "disc menu textures");
            ui.ApplyTitle(textures);
            Render(ui, Path.Combine(previews, "disc-menu.png"));
            Check(ui.Find<Image>("City").Source == textures["background"] &&
                ui.Find<Grid>("Poster").Visibility == Visibility.Collapsed &&
                Math.Abs(play.TranslatePoint(new Point(play.ActualWidth / 2, 0), surface).X - 600) < 1 &&
                dlc.TranslatePoint(new Point(0, dlc.ActualHeight), surface).Y < 606, "disc menu positioning");
            dlc.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            Check(ui.Find<TextBlock>("GameTab").Text == "DLC" && ui.Find<TextBlock>("DlcMessage").Text.Contains("Title Update 6"),
                "DLC tab should explain base setup");
            ui.ApplyDlcStatus("Dlc1", "installed");
            ui.ApplyDlcStatus("Dlc2", "ready");
            ui.Find<TextBlock>("DlcMessage").Text = "";
            ui.Find<Button>("RefreshDlc").IsEnabled = true;
            status.Text = "Ready to play";
            var first = ui.Find<Button>("Dlc1");
            var second = ui.Find<Button>("Dlc2");
            Render(ui, Path.Combine(previews, "disc-dlc.png"));
            Check(first.IsEnabled && (string)first.Content == "Verify" && second.IsEnabled &&
                (string)second.Content == "Install" && second.TranslatePoint(new Point(0, second.ActualHeight),
                    ui.Find<Button>("RefreshDlc")).Y < 0, "independent DLC actions or layout");
            foreach (var state in new[] { "missing", "invalid", "multiple", "damaged" })
            {
                ui.ApplyDlcStatus("Dlc2", state);
                Check((string)first.Content == "Verify" && (string)second.Content == (state == "damaged" ? "Repair" : "Browse…"),
                    "DLC recovery " + state);
            }
            ui.ApplyDlcStatus("Dlc2", "damaged", true);
            Check((string)second.Content == "Browse…", "manual selection after automatic repair fails");
            ui.Navigate("Options");
            Render(ui, Path.Combine(previews, "disc-settings.png"));
            Check(ui.Find<TextBlock>("GameTab").Text == "Settings", "disc menu tab");
            ui.Navigate("Home");
            ui.ApplyTitle(null);
            Render(ui, Path.Combine(previews, "disc-removed.png"));
            Check(ui.Find<Image>("City").Source == null && ui.Find<Grid>("Poster").Visibility == Visibility.Visible &&
                ui.Find<StackPanel>("Choices").HorizontalAlignment == HorizontalAlignment.Left, "disc removal fallback");
            mods.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            Check(ui.Find<StackPanel>("ModsPage").Visibility == Visibility.Visible &&
                ui.Find<TextBlock>("ModTitle").Text == "Judge Dredd" && !action.IsEnabled &&
                ui.Find<TextBlock>("ModMessage").Text.Contains("support folder"), "missing helper recovery");
            Action<string, string, string, string> preview = (state, label, message, caption) =>
            {
                ui.ApplyModStatus(state + "|" + message);
                status.Text = state == "unavailable" ? "Setup required" : "Ready to play";
                Render(ui, Path.Combine(previews, "portable-mods-" + state + ".png"));
                Check(ui.Find<TextBlock>("ModState").Text == label && ui.Find<TextBlock>("ModMessage").Text == message &&
                    (string)action.Content == caption && action.IsEnabled == (state != "unavailable"), "mod state " + state);
                Check(action.TranslatePoint(new Point(0, action.ActualHeight), surface).Y < 637 &&
                    action.TranslatePoint(new Point(0, 0), ui.Find<TextBlock>("ModMessage")).Y >
                        ui.Find<TextBlock>("ModMessage").ActualHeight, "mod action overlap " + state);
            };
            preview("available", "Ready to install", "Download the optional Agent and install it here.", "Download and install");
            preview("enabled", "Enabled", "Judge Dredd will appear when you next start the game.", "Disable");
            preview("disabled", "Disabled", "The mod is installed. Enable it to use Judge Dredd again.", "Enable");
            preview("repair", "Repair needed", "Some mod files are missing. Reinstall to restore them.", "Reinstall");
            preview("unavailable", "Unavailable", "Install Free-For-All or Four-Play before adding Judge Dredd.", "Download and install");
            foreach (string invalid in new[] { null, "available", "disabled| ", "unknown|Message" })
            {
                bool rejected = false;
                try { ui.ApplyModStatus(invalid); }
                catch (InvalidDataException) { rejected = true; }
                Check(rejected && !action.IsEnabled, "invalid mod response accepted");
            }
            ui.Navigate("Home");
        }

        [STAThread]
        static int Main(string[] args)
        {
            if (args.Length >= 2 && args[0] == "-B")
            {
                if (args[1] == @"support\payload\setup_backend.py")
                {
                    if (args.Length == 3 && args[2] == "scan")
                    {
                        Console.WriteLine("asset game ready\nasset update ready\nasset build missing");
                        return 0;
                    }
                    if (args.Length < 5 || args[2] != "--root=" + Directory.GetCurrentDirectory() + "\\" ||
                        args[3] != "--recomplauncher") return 2;
                    Console.OutputEncoding = new System.Text.UTF8Encoding(false);
                    Console.WriteLine("progress 0.125 V\u00e9rification");
                    Console.WriteLine(String.Join("|", args.Skip(4)));
                    if (args[4] == "launch") return 43;
                    if (args.Length == 5) return 0;
                    Console.Error.WriteLine("wrong-input game Pi\u00e8ce");
                    return 7;
                }
                if (args[1] == @"support\payload\check_updates.py")
                {
                    Console.WriteLine("update|v0.1.4");
                    return 0;
                }
                int pid;
                if (args.Length != 6 || args[1] != @"support\payload\incremental.py" || args[2] != "--install" ||
                    args[3] != "v0.1.4" || args[4] != "--wait-pid" || !Int32.TryParse(args[5], out pid) || pid <= 0)
                    return 2;
                Console.WriteLine("progress 0.5 Installing update");
                if (!File.Exists("allow-restart")) { Console.Error.WriteLine("Download failed"); return 1; }
                Console.WriteLine("restart");
                return 0;
            }
            if (args.Length == 1 && args[0] == "--fixture-scan")
            {
                Console.WriteLine("asset update ready\nasset dlc1 missing\nasset dlc2 invalid\nasset game multiple\nasset build missing");
                return 0;
            }
            if (args.Length > 0 && args[0] == "--fixture-update")
            {
                if (args.Length > 1 && args[1] == "sleep") System.Threading.Thread.Sleep(2000);
                Console.WriteLine(args.Length == 1 ? "Current release" : "Offline");
                return args.Length == 1 ? 0 : 1;
            }
            if (args.Length > 0 && args[0] == "--fixture-prepare")
            {
                Console.WriteLine("progress 0.75 Checking game files");
                if (args.Length == 1) return 0;
                Console.Error.WriteLine("Missing files");
                return 1;
            }
            if (args.Length > 0 && args[0] == "--fixture-mod")
            {
                Console.WriteLine("progress 0.5 Downloading Judge Dredd");
                if (args.Length > 1) { Console.Error.WriteLine("Download failed"); return 1; }
                Console.WriteLine("enabled|Installed and enabled.");
                return 0;
            }
            try
            {
                if (args.Length == 1 && args[0] == "--fixture-controller") return ControllerFixture();
                RuntimeTests.Run();
                string root = Directory.GetCurrentDirectory();
                string previews = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "tests");
                Directory.CreateDirectory(previews);
                var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
                var ui = new Launcher(root);
                Check(ui.Window.Title == "Crackdown: The Agency Edition" &&
                    ui.Find<TextBlock>("Edition").Text == "THE AGENCY EDITION", "edition header");
                var choices = ui.Find<StackPanel>("Choices").Children.Cast<Button>().Select(button => button.Name);
                Check(choices.SequenceEqual(new[] { "Play", "Files", "Options" }), "unexpected launcher choices");
                Check(typeof(Launcher).Assembly.GetManifestResourceNames().SequenceEqual(new[] { "PacificCity.MainWindow" }), "unexpected embedded resources");
                bool compatible = Runtime.SupportsUpdate(Path.Combine(root, @"out\build\release"));
                Check(ui.Find<Button>("Play").IsEnabled == (compatible && !Runtime.IsRunning()), "TU6 and duplicate game guard");
                Check(ui.Find<CheckBox>("Diagnostic").IsChecked == false, "sticky diagnostics");
                Check(ui.Find<Canvas>("Skyline").Children.Count > 0 && ui.Find<Canvas>("Beacon") != null &&
                    ui.Find<TextBlock>("Wordmark").Text == "CRACKDOWN", "missing vector skyline or header");
                Render(ui, Path.Combine(previews, "home.png"));
                Check(ui.Window.Icon != null && ui.Find<Image>("Insignia").Source == ui.Window.Icon, "taskbar and title icon");
                ui.Navigate("Options");
                Render(ui, Path.Combine(previews, "options.png"));
                Check(ui.Find<Button>("CheckUpdates").Visibility == Visibility.Collapsed, "update check without portable backend");
                ui.Navigate("Files");
                Render(ui, Path.Combine(previews, "files.png"));
                Check(ui.Find<Button>("Prepare").Visibility == Visibility.Collapsed, "setup exposed in development launcher");
                Check(!ui.Find<StackPanel>("FilesPage").Children.OfType<CheckBox>().Any(), "unexpected game files switch");
                var packages = ui.Find<StackPanel>("Packages").Children.Cast<DockPanel>();
                Check(packages.Select(row => ((TextBlock)row.Children[1]).Text).SequenceEqual(
                    new[] { "Title Update 6", "Free-For-All Pack", "Four-Play Pack" }), "package labels");
                Check(packages.All(row => ((TextBlock)row.Children[0]).Text == "Verified"), "automatic package checks");
                ui.Find<Button>("Refresh").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                Check(ui.Find<Button>("Play").IsEnabled == (compatible && !Runtime.IsRunning()), "TU6 launch guard");
                Check(ui.Find<TextBlock>("GameState").Text.Contains(compatible ? "verified" : "TU6 game build"),
                    "game build verification");
                Render(ui, Path.Combine(previews, "tu6.png"));
                var refresh = ui.Find<Button>("Refresh");
                Check(refresh.TranslatePoint(new Point(0, refresh.ActualHeight), ui.Find<Grid>("Surface")).Y < 637,
                    "game files overlap footer");
                ui.Navigate("Home");
                Check(ui.Find<Grid>("Home").IsVisible || ui.Find<Grid>("Home").Visibility == Visibility.Visible, "back");
                ui.Window.Close();
                Runtime.AssumeGameClosed = true;
                var test = Path.Combine(previews, "isolated-"+Guid.NewGuid().ToString("N"));
                var browser = new Launcher(test);
                Check(!browser.Find<Button>("Play").IsEnabled, "missing game should disable Play");
                Check(browser.Find<StackPanel>("Packages").Children.Cast<DockPanel>().All(
                    row => ((TextBlock)row.Children[0]).Text == "Not installed"), "missing optional content");
                browser.Navigate("Options");
                var quiet = browser.Find<CheckBox>("Quiet");
                quiet.IsChecked = true;
                quiet.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                Check(Runtime.SkipIntroPreference(test) == null, "unrelated settings forced an intro preference");
                browser.Find<CheckBox>("Diagnostic").IsChecked = true;
                browser.Window.Close();
                var reopen = new Launcher(test);
                Check(reopen.Find<CheckBox>("Quiet").IsChecked == true, "motion preference");
                Check(reopen.Find<CheckBox>("SkipIntro").IsChecked == true, "legacy preferences default to skipping intro");
                Check(reopen.Find<CheckBox>("Diagnostic").IsChecked == false, "diagnostic preference");
                reopen.Window.Close();
                File.Delete(Path.Combine(test, @"out\launcher\preferences.ini"));
                foreach (string sub in new[] { @"out\launcher", "out" })
                    Directory.Delete(Path.Combine(test, sub));
                Directory.CreateDirectory(Path.Combine(test, "game"));
                Directory.CreateDirectory(Path.Combine(test, "assets"));
                Directory.CreateDirectory(Path.Combine(test, @"launcher\logs"));
                File.WriteAllText(Path.Combine(test, @"launcher\logs\prepare.log"), "fixture");
                string settings = Path.Combine(test, @"game\settings.toml");
                File.WriteAllText(settings, "skip_intro = false\n");
                var portable = new Launcher(test);
                var primary = portable.Find<Button>("Play");
                Check(primary.IsEnabled && (string)primary.Content == "Install", "first launch offers Install");
                Render(portable, Path.Combine(previews, "portable-install.png"));
                ModPreviews(portable, previews);
                primary.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                Render(portable, Path.Combine(previews, "portable-files.png"));
                var prepare = portable.Find<Button>("Prepare");
                refresh = portable.Find<Button>("Refresh");
                Check(prepare.Visibility == Visibility.Visible && !prepare.IsEnabled && refresh.IsEnabled &&
                    portable.Find<TextBlock>("Heading").Text == "Install game" &&
                    portable.Find<StackPanel>("Packages").Children.Count == 2 &&
                    portable.Find<TextBlock>("FileHelp").Text.Contains("optional"), "failed scan must offer base files only");
                Check(portable.Find<Button>("Log").Visibility == Visibility.Collapsed && portable.Find<Button>("Folder").IsEnabled,
                    "old setup log visible or missing assets folder");
                Check(prepare.TranslatePoint(new Point(prepare.ActualWidth, 0), refresh).X < 0 &&
                    refresh.TranslatePoint(new Point(0, refresh.ActualHeight), portable.Find<Grid>("Surface")).Y < 637,
                    "portable controls overlap");
                portable.Navigate("Options");
                var intro = portable.Find<CheckBox>("SkipIntro");
                Check(intro.IsChecked == false, "existing intro setting ignored");
                intro.IsChecked = true;
                intro.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                var updates = portable.Find<Button>("CheckUpdates");
                var status = portable.Find<TextBox>("UpdateResult");
                Check(updates.Visibility == Visibility.Visible && updates.IsEnabled && status.IsReadOnly,
                    "portable update check");
                status.Visibility = Visibility.Visible;
                status.Text = "Update checks will be available after the first GitLab release.";
                Render(portable, Path.Combine(previews, "portable-options.png"));
                Check(intro.ActualHeight >= 44 && intro.TranslatePoint(new Point(0, intro.ActualHeight),
                    portable.Find<CheckBox>("Diagnostic")).Y < 0, "intro switch size or overlap");
                status.Text = new string('X', 250);
                portable.Find<Grid>("Surface").UpdateLayout();
                Check(status.TranslatePoint(new Point(0, status.ActualHeight), portable.Find<Grid>("Surface")).Y < 637 &&
                    status.ExtentHeight > status.ViewportHeight, "long update information hidden by footer");
                Check(portable.Find<Button>("Log").Visibility == Visibility.Collapsed, "setup log shown as game log");
                portable.Find<CheckBox>("Quiet").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                portable.Window.Close();
                Check(File.Exists(Path.Combine(test, @"launcher\preferences.ini")), "portable preference location");
                var saved = new Launcher(test);
                Check(saved.Find<CheckBox>("SkipIntro").IsChecked == true &&
                    File.ReadAllText(settings) == "skip_intro = false\n", "intro preference or game settings changed");
                saved.Window.Close();
                string managed = Path.Combine(test, "Managed data");
                string previous = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
                try
                {
                    Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", managed);
                    var client = new Launcher(test);
                    client.Navigate("Options");
                    var button = client.Find<Button>("CheckUpdates");
                    Check(button.Visibility == Visibility.Collapsed && !button.IsEnabled &&
                        client.Find<TextBlock>("ManagedUpdates").Visibility == Visibility.Visible, "managed update UI");
                    Check((string)client.Find<Button>("Folder").ToolTip == Path.Combine(managed, "assets") &&
                        client.Find<Button>("Folder").IsEnabled, "open managed assets for skipped setup");
                    client.Find<CheckBox>("Quiet").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                    Check(File.Exists(Path.Combine(managed, @"launcher\preferences.ini")), "managed launcher settings");
                    client.Window.Close();
                }
                finally { Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", previous); }
                File.Delete(Path.Combine(managed, @"launcher\preferences.ini"));
                foreach (string sub in new[] { "launcher", "assets", "mods", "" })
                    Directory.Delete(Path.Combine(managed, sub));
                File.Delete(settings);
                File.Delete(Path.Combine(test, @"launcher\preferences.ini"));
                File.Delete(Path.Combine(test, @"launcher\logs\prepare.log"));
                foreach (string sub in new[] { @"launcher\logs", "launcher", "game", "assets", "" })
                    Directory.Delete(Path.Combine(test, sub));
                app.Shutdown();
                Console.WriteLine("PASS development and portable launchers, both asset layouts, setup command, progress, update results, failures and timeout, package status and layout, duplicate guard, motion preference and one-shot diagnostics.");
                return 0;
            }
            catch (Exception e) { Console.Error.WriteLine(e); return 1; }
        }
    }
}
