using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using InputKey = System.Windows.Input.Key;
using WpfPath = System.Windows.Shapes.Path;

namespace PacificCity
{
    internal sealed partial class Launcher
    {
        readonly string root, data, game, preferences;
        readonly bool portable;
        internal readonly Window Window;
        readonly Button play;
        readonly CheckBox quiet, diagnostic, minimize, intro;
        bool? skipIntro;
        readonly DispatcherTimer watch = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
        readonly DispatcherTimer controller = new DispatcherTimer();
        readonly ButtonBase[] actions;
        int padIndex = -1;
        bool armed, lastPad;
        InputKey lastKey, mappedKey;
        long lastInput;
        string log;
        string current = "Home", problem;
        string modAction, modOperation, updateTag;
        bool updating;
        bool running, playing, loading, started, checking, inputsReady;
        bool NeedsInstall { get { return portable && problem != null; } }
        Button selection;
        static readonly SolidColorBrush Cyan = new SolidColorBrush(Color.FromRgb(117, 222, 255));
        static readonly SolidColorBrush Muted = new SolidColorBrush(Color.FromRgb(176, 204, 233));

        internal T Find<T>(string name) where T : FrameworkElement { return (T)Window.FindName(name); }
        Button Key(string name) { return Find<Button>(name); }
        internal Launcher(string basePath)
        {
            root = basePath;
            string managed = Runtime.ManagedData(root);
            data = managed ?? root;
            game = managed ?? Runtime.GameDirectory(root);
            portable = Runtime.Portable(root);
            if (portable && managed != null)
            {
                // Skip Easy Setup opens this UI before the manager has copied any inputs.
                Directory.CreateDirectory(Path.Combine(data, "assets"));
                Directory.CreateDirectory(Path.Combine(data, "mods"));
            }
            preferences = Runtime.PreferencesPath(root);
            using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("PacificCity.MainWindow"))
                Window = (Window)XamlReader.Load(stream);
            var area = SystemParameters.WorkArea;
            double scale = Math.Min(1, Math.Min(area.Width / Window.Width, area.Height / Window.Height));
            Window.Width *= scale;
            Window.Height *= scale;
#if LAUNCHER_ICON
            using (var icon = System.Drawing.Icon.ExtractAssociatedIcon(Assembly.GetExecutingAssembly().Location))
            {
                Window.Icon = System.Windows.Interop.Imaging.CreateBitmapSourceFromHIcon(icon.Handle,
                    Int32Rect.Empty, BitmapSizeOptions.FromEmptyOptions());
                Window.Icon.Freeze();
            }
#else
            Window.Icon = (ImageSource)Window.Resources["Badge"];
#endif
            play = Key("Play");
            quiet = Find<CheckBox>("Quiet");
            diagnostic = Find<CheckBox>("Diagnostic");
            minimize = Find<CheckBox>("MinimizeOnPlay");
            intro = Find<CheckBox>("SkipIntro");
            actions = new ButtonBase[] { play, Key("Files"), Key("Options"), Key("Mods"), Key("Dlc"), Key("Back"), Key("ModAction"),
                Key("Dlc1"), Key("Dlc2"), Key("RefreshDlc"),
                quiet, minimize, intro, diagnostic, Key("CheckUpdates"), Key("Prepare"), Key("Refresh"),
                Key("Folder"), Key("Log"), Key("Minimize"), Key("Close") };
            LoadPreferences();
            quiet.Click += delegate { UpdateMotion(); SavePreferences(); };
            minimize.Click += delegate { SavePreferences(); };
            intro.Click += delegate { skipIntro = intro.IsChecked; SavePreferences(); };
            diagnostic.Click += delegate { ShowStatus(); };
            play.Click += delegate { if (NeedsInstall) Navigate("Files"); else Launch(); };
            if (!portable)
            {
                Find<StackPanel>("Choices").Children.Remove(Key("Mods"));
                Find<StackPanel>("Choices").Children.Remove(Key("Dlc"));
            }
            else SizeChoices(false);
            foreach (Button button in Find<StackPanel>("Choices").Children)
            {
                var target = button;
                if (button != play) button.Click += delegate { Navigate(target.Name); };
                button.MouseEnter += delegate { Select(target); };
                button.GotKeyboardFocus += delegate { Select(target); };
            }
            Key("Back").Click += delegate { Navigate("Home"); };
            Key("Refresh").Click += delegate { CheckFiles(); };
            if (portable)
            {
                Find<TextBlock>("FileHeading").Text = "Installation status";
                Find<TextBlock>("FileListHeading").Text = "Required files";
                Key("Refresh").Width = 252;
                Key("Prepare").Visibility = Visibility.Visible;
                Key("Prepare").Click += delegate { PrepareFiles(); };
                if (!Runtime.Managed)
                {
                    Key("CheckUpdates").Visibility = Visibility.Visible;
                    Key("CheckUpdates").Click += delegate { CheckUpdates(); };
                }
                else
                {
                    Key("CheckUpdates").IsEnabled = false;
                    Find<TextBlock>("ManagedUpdates").Visibility = Visibility.Visible;
                }
                Key("ModAction").Click += delegate { ManageMod(modAction); };
                Key("Dlc1").Click += delegate { ManageDlc("dlc1"); };
                Key("Dlc2").Click += delegate { ManageDlc("dlc2"); };
                Key("RefreshDlc").Click += delegate { ManageDlc(); };
            }
            Key("Folder").Click += delegate { Open(FolderPath()); };
            Key("Log").Click += delegate { Open(log); };
            Key("Minimize").Click += delegate { Window.WindowState = WindowState.Minimized; };
            Key("Close").Click += delegate { Window.Close(); };
            Find<Border>("TitleBar").MouseLeftButtonDown += delegate(object sender, MouseButtonEventArgs e)
            {
                if (e.ButtonState == MouseButtonState.Pressed && !Key("Close").IsMouseOver && !Key("Minimize").IsMouseOver)
                    Window.DragMove();
            };
            Window.PreviewKeyDown += delegate(object sender, KeyEventArgs e)
            {
                if (Keyboard.Modifiers == ModifierKeys.None && DuplicateInput(e.Key, false, e.IsRepeat))
                {
                    e.Handled = true;
                    return;
                }
                if ((e.Key == InputKey.Escape || e.Key == InputKey.Back) && current != "Home")
                {
                    Navigate("Home");
                    e.Handled = true;
                }
            };
            controller.Tick += delegate { ReadController(); };
            watch.Tick += delegate { Poll(); };
            Window.Loaded += delegate
            {
                if (started) return;
                started = true;
                watch.Start();
                RefreshTitle();
                UpdateMotion();
                (play.IsEnabled ? play : Key("Files")).Focus();
            };
            Window.StateChanged += delegate { UpdateMotion(); };
            Window.Activated += delegate
            {
                if (!started) return;
                Poll();
                if (portable && current == "Files" && !inputsReady && !running && !loading && !checking) CheckFiles();
                if (current == "Mods") ManageMod("status");
                UpdateMotion();
            };
            Window.Deactivated += delegate { UpdateMotion(); };
            Window.Closing += (sender, e) => { if (updating) e.Cancel = true; };
            SystemParameters.StaticPropertyChanged += EnvironmentChanged;
            Window.Closed += delegate
            {
                started = false;
                watch.Stop();
                controller.Stop();
                SystemParameters.StaticPropertyChanged -= EnvironmentChanged;
            };
            CheckFiles();
        }

        [StructLayout(LayoutKind.Sequential)]
        struct PadState
        {
            public uint Packet;
            public ushort Buttons;
            public byte LeftTrigger, RightTrigger;
            public short X, Y, RightX, RightY;
        }

        [DllImport("xinput1_4.dll", ExactSpelling = true)]
        [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
        static extern uint XInputGetState(uint index, out PadState state);

        void UpdateController()
        {
            bool active = started && Window.IsActive && Window.WindowState != WindowState.Minimized && !running && !loading;
            if (controller.IsEnabled == active) return;
            armed = false;
            padIndex = -1;
            controller.Interval = TimeSpan.FromMilliseconds(25);
            controller.IsEnabled = active;
        }

        void ReadController()
        {
            if (!controller.IsEnabled || !Window.IsActive) return;
            try
            {
                PadState state;
                for (int i = 0; i < 4; ++i)
                {
                    if (padIndex != -1 && i != padIndex) continue;
                    if (XInputGetState((uint)i, out state) != 0) continue;
                    if (padIndex == -1) controller.Interval = TimeSpan.FromMilliseconds(25);
                    padIndex = i;
                    ControllerInput(state.Buttons, state.X, state.Y);
                    return;
                }
                armed = false;
                padIndex = -1;
                controller.Interval = TimeSpan.FromMilliseconds(750);
            }
            catch (DllNotFoundException) { controller.Stop(); }
            catch (EntryPointNotFoundException) { controller.Stop(); }
        }

        // Some Steam Input layouts also send a keyboard event for the same press.
        internal bool DuplicateInput(InputKey key, bool pad, bool repeat = false)
        {
            if (key == InputKey.Space) key = InputKey.Return;
            if (key == InputKey.Back) key = InputKey.Escape;
            if (!pad && !repeat) mappedKey = InputKey.None;
            if (repeat && key == mappedKey) return true;
            long now = Stopwatch.GetTimestamp();
            if (lastKey == key && lastPad != pad && now - lastInput < Stopwatch.Frequency / 8)
            {
                mappedKey = key;
                return true;
            }
            lastKey = key;
            lastPad = pad;
            lastInput = now;
            return false;
        }

        internal void ControllerInput(int buttons, int x, int y)
        {
            int tilt = Math.Max(Math.Abs(x), Math.Abs(y));
            if ((buttons & 0x300F) == 0 && tilt < 10000) armed = true;
            if (!armed) return;
            InputKey key;
            if ((buttons & 0x2000) != 0) key = InputKey.Escape;
            else if ((buttons & 0x1000) != 0) key = InputKey.Return;
            else if ((buttons & 1) != 0) key = InputKey.Up;
            else if ((buttons & 2) != 0) key = InputKey.Down;
            else if ((buttons & 4) != 0) key = InputKey.Left;
            else if ((buttons & 8) != 0) key = InputKey.Right;
            else if (tilt < 18000) return;
            else if (Math.Abs(y) == tilt) key = y > 0 ? InputKey.Up : InputKey.Down;
            else key = x < 0 ? InputKey.Left : InputKey.Right;
            armed = false;
            if (DuplicateInput(key, true)) return;
            if (key == InputKey.Escape)
            {
                if (current != "Home") Navigate("Home");
                return;
            }
            var visible = actions.Where(item => item.IsVisible && item.IsEnabled).ToList();
            if (visible.Count == 0) return;
            var focus = FocusManager.GetFocusedElement(Window) as ButtonBase;
            int index = visible.IndexOf(focus);
            if (key == InputKey.Return && index >= 0)
            {
                var toggle = focus as CheckBox;
                if (toggle != null) toggle.IsChecked = toggle.IsChecked != true;
                focus.RaiseEvent(new RoutedEventArgs(ButtonBase.ClickEvent, focus));
                return;
            }
            int step = key == InputKey.Up || key == InputKey.Left ? -1 : 1;
            FocusManager.SetFocusedElement(Window, visible[index < 0 ? 0 : (index + step + visible.Count) % visible.Count]);
        }

        void EnvironmentChanged(object sender, System.ComponentModel.PropertyChangedEventArgs e)
        {
            if (e.PropertyName == "HighContrast") RefreshTitle();
            if (e.PropertyName == "ClientAreaAnimation" || e.PropertyName == "HighContrast") UpdateMotion();
        }

        void LoadPreferences()
        {
            try
            {
                var rows = File.Exists(preferences) ? File.ReadAllLines(preferences) : new string[0];
                skipIntro = Runtime.SkipIntroPreference(root, rows);
                intro.IsChecked = skipIntro ?? Runtime.SkipIntroDefault(root);
                quiet.IsChecked = rows.Contains("reduce_motion=1");
                minimize.IsChecked = !rows.Contains("minimize=0");
            }
            catch (Exception e) { Error("Could not read launcher settings.", e); }
        }

        void SavePreferences()
        {
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(preferences));
                string temp = preferences + ".new";
                var rows = new List<string> { "reduce_motion=" + (quiet.IsChecked == true ? "1" : "0"),
                                              "minimize=" + (minimize.IsChecked == true ? "1" : "0") };
                if (skipIntro.HasValue) rows.Add("skip_intro=" + (skipIntro.Value ? "1" : "0"));
                File.WriteAllLines(temp, rows);
                if (File.Exists(preferences)) File.Replace(temp, preferences, null);
                else File.Move(temp, preferences);
            }
            catch (Exception e) { Error("Settings will only apply until the launcher closes.", e); }
        }

        void UpdateMotion()
        {
            UpdateController();
            bool systemOff = !SystemParameters.ClientAreaAnimation || SystemParameters.HighContrast;
            quiet.IsEnabled = !systemOff;
            Find<TextBlock>("QuietHelp").Text = systemOff ? "Windows has disabled animation." :
                "Use a still skyline and turn off menu animations.";
            bool reduced = systemOff || quiet.IsChecked == true;
            bool animate = started && Window.IsActive && !reduced && Window.WindowState != WindowState.Minimized;
            var glint = Find<FrameworkElement>("Glint");
            if (animate == playing) return;
            playing = animate;
            if (!animate)
            {
                glint.BeginAnimation(Canvas.LeftProperty, null);
                glint.Visibility = Visibility.Hidden;
                Find<WpfPath>("Marker").BeginAnimation(Canvas.TopProperty, null);
                Select(selection ?? play);
                Find<FrameworkElement>("Beacon").BeginAnimation(UIElement.OpacityProperty, null);
                return;
            }
            glint.Visibility = play.IsEnabled ? Visibility.Visible : Visibility.Hidden;
            glint.BeginAnimation(Canvas.LeftProperty, new DoubleAnimation(65, 369, TimeSpan.FromSeconds(3.2)) {
                AutoReverse = true, RepeatBehavior = RepeatBehavior.Forever, AccelerationRatio = .22, DecelerationRatio = .22 });
            Find<FrameworkElement>("Beacon").BeginAnimation(UIElement.OpacityProperty,
                new DoubleAnimation(.34, 1, TimeSpan.FromSeconds(2.4)) {
                    AutoReverse = true, RepeatBehavior = RepeatBehavior.Forever });
        }

        void Select(Button button)
        {
            if (current != "Home" || !button.IsArrangeValid) return;
            selection = button;
            var marker = Find<WpfPath>("Marker");
            double top = button.TranslatePoint(new Point(0, button.ActualHeight * .5), Find<Canvas>("Effects")).Y - 9;
            double last = Canvas.GetTop(marker);
            marker.BeginAnimation(Canvas.TopProperty, null);
            Canvas.SetTop(marker, top);
            if (playing && top != last)
                marker.BeginAnimation(Canvas.TopProperty, new DoubleAnimation(last, top, TimeSpan.FromMilliseconds(160)) {
                    EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }, FillBehavior = FillBehavior.Stop });
        }

        internal void Navigate(string page)
        {
            if (updating) return;
            bool main = page == "Home";
            var home = Find<Grid>("Home");
            var panel = Find<Grid>("Panel");
            home.Visibility = main ? Visibility.Visible : Visibility.Collapsed;
            panel.Visibility = main ? Visibility.Collapsed : Visibility.Visible;
            play.IsDefault = main;
            foreach (string key in new[] { "Options", "Files", "Mods", "Dlc" })
                Find<FrameworkElement>(key+"Page").Visibility = key == page ? Visibility.Visible : Visibility.Collapsed;
            var old = current;
            current = page;
            Find<TextBlock>("GameTab").Text = main ? "Main Menu" : Key(page).Content.ToString();
            if (main)
            {
                home.UpdateLayout();
                var pick = old == "Home" || (portable && old == "Files") ? play : Key(old);
                if (pick.IsEnabled) pick.Focus();
                Select(pick);
            }
            else
            {
                Find<TextBlock>("Heading").Text = Key(page).Content.ToString();
                if (page == "Files" && !loading && !checking) CheckFiles();
                if (page == "Mods") ManageMod("status");
                if (page == "Dlc") ManageDlc();
                Key("Back").Focus();
            }
            if (portable) ShowStatus();
            if (playing) (main ? home : panel).BeginAnimation(UIElement.OpacityProperty,
                new DoubleAnimation(.3, 1, TimeSpan.FromMilliseconds(180)) { FillBehavior = FillBehavior.Stop });
        }

        void Poll()
        {
            RefreshTitle();
            if (loading || checking || modOperation != null) return;
            bool active = Runtime.IsRunning();
            if (active == running) return;
            running = active;
            CheckFiles();
            if (current == "Mods") ManageMod("status");
            if (current == "Dlc") ManageDlc();
        }

        string FolderPath()
        {
            if (portable && current == "Mods") return Path.Combine(data, "mods");
            if (portable && current == "Dlc") return Runtime.InputDirectory(root);
            return portable && (current == "Files" || NeedsInstall) ? Path.Combine(data, "assets") : game;
        }

        void ShowStatus()
        {
            UpdateController();
            string status = updating ? "Updating Crackdown" : running ? "Game running" : modOperation != null ? modOperation :
                            loading ? "Preparing files" : checking ? "Checking files" :
                            NeedsInstall ? (inputsReady ? "Ready to install" : "Setup required") : problem != null ? "Check game files" :
                            diagnostic.IsChecked == true ? "Diagnostic run ready" : "Ready to play";
            play.IsEnabled = !running && !loading && modOperation == null && (NeedsInstall || (!checking && problem == null));
            play.Content = running ? "Playing" : NeedsInstall ? "Install" : "Play";
            play.Tag = running ? "\uE7FC" : NeedsInstall ? "\uE896" : "\uE768";
            Key("Files").Visibility = NeedsInstall && !running ? Visibility.Collapsed : Visibility.Visible;
            Key("Files").IsEnabled = modOperation == null;
            if (portable) Key("Mods").IsEnabled = Key("Dlc").IsEnabled = !loading && !checking && modOperation == null;
            if (current == "Files") Find<TextBlock>("Heading").Text = NeedsInstall ? "Install game" : "Game files";
            if (portable)
                Find<TextBlock>("FileHelp").Text = NeedsInstall && !inputsReady ?
                    "Put your ISO or extracted disc folder and Title Update 6 in assets, then refresh. Add-ons are optional." :
                    "Title Update 6 may change existing saves. Install optional packs separately under DLC.";
            Find<FrameworkElement>("Glint").Visibility = playing && play.IsEnabled ? Visibility.Visible : Visibility.Hidden;
            Find<TextBlock>("Status").Text = status;
            Find<System.Windows.Shapes.Ellipse>("Signal").Fill = running || checking || loading || modOperation != null ? Cyan : problem != null && !inputsReady ? Brushes.Orange :
                new SolidColorBrush(Color.FromRgb(76, 249, 192));
            Key("Log").Visibility = File.Exists(log) ? Visibility.Visible : Visibility.Collapsed;
            string folder = FolderPath();
            Key("Folder").ToolTip = folder;
            Key("Folder").IsEnabled = Directory.Exists(folder);
            Key("Refresh").IsEnabled = !loading && !checking;
            Key("Prepare").IsEnabled = inputsReady && !running && !loading && !checking;
        }

        void Package(string label, string state)
        {
            var row = new DockPanel { Margin = new Thickness(0, 0, 14, 9) };
            var value = new TextBlock { Text = state, FontSize = 15,
                Foreground = state == "Verified" || state == "Installed" ? Cyan :
                    state == "Checking…" || state == "Not installed" ? Muted : Brushes.Orange };
            DockPanel.SetDock(value, Dock.Right);
            row.Children.Add(value);
            row.Children.Add(new TextBlock { Text = label, FontSize = 17 });
            Find<StackPanel>("Packages").Children.Add(row);
        }

        static readonly string[] InputKeys = { "game", "update" };
        static readonly string[] InputNames = { "Game disc", "Title Update 6" };

        void ShowInputs(string[] states)
        {
            Find<StackPanel>("Packages").Children.Clear();
            for (int i = 0; i < states.Length; ++i)
                Package(InputNames[i], states[i] ?? "Checking…");
        }

        async void CheckFiles()
        {
            if (checking || loading || modOperation != null) return;
            inputsReady = false;
            Find<StackPanel>("Packages").Children.Clear();
            bool canInstall;
            problem = Runtime.Verify(root, portable ? null : (Action<string, string>)Package, out canInstall);
            running = Runtime.IsRunning();
            var label = Find<TextBlock>("GameState");
            label.Text = problem ?? "Game files verified. Ready to play.";
            label.ToolTip = label.Text;
            if (!portable || current != "Files")
            {
                ShowStatus();
                return;
            }
            checking = true;
            var states = new string[InputKeys.Length];
            bool? built = null;
            ShowInputs(states);
            label.Text = "Checking files in assets…";
            label.ToolTip = null;
            ShowStatus();
            try
            {
                await Runtime.RunHelper(Runtime.ScanStart(root), text => label.Text = text, onAsset: line =>
                {
                    string[] fields = line.Split(' ');
                    if (fields.Length != 3) return;
                    if (fields[1] == "build") { built = fields[2] == "ready"; return; }
                    int i = Array.IndexOf(InputKeys, fields[1]);
                    if (i < 0) return;
                    switch (fields[2])
                    {
                        case "ready": states[i] = "Verified"; break;
                        case "installed": states[i] = "Installed"; break;
                        case "missing": states[i] = "Missing"; break;
                        case "multiple": states[i] = "Multiple found"; break;
                        default: states[i] = "Invalid file"; break;
                    }
                    ShowInputs(states);
                });
                if (!built.HasValue || states.Contains(null)) throw new InvalidDataException("Incomplete file check.");
                inputsReady = canInstall && states.All(state => state == "Verified" || state == "Installed");
                if (canInstall && !inputsReady)
                    problem = states.Contains("Multiple found") ? "Keep only one copy of each required file in assets, then refresh." :
                        "Add or replace the marked files in assets, then refresh.";
                else if (!built.Value && problem == null) problem = "Select Prepare files to rebuild the game.";
                label.Text = inputsReady && NeedsInstall ? "Ready to install. Select Prepare files." :
                    problem ?? "Game files verified. Ready to play.";
            }
            catch (Exception e)
            {
                ShowInputs(states.Select(state => state ?? "Unchecked").ToArray());
                label.Text = problem = "Could not verify files. " + e.Message;
            }
            finally
            {
                label.ToolTip = label.Text;
                checking = false;
                running = Runtime.IsRunning();
                ShowStatus();
            }
        }

        async void PrepareFiles()
        {
            if (!inputsReady || checking || loading || modOperation != null) return;
            if (Runtime.IsRunning()) { CheckFiles(); return; }
            loading = true;
            var label = Find<TextBlock>("GameState");
            bool trace = diagnostic.IsChecked == true;
            diagnostic.IsChecked = false;
            log = null;
            ShowStatus();
            label.Text = "Checking files in assets…";
            label.ToolTip = null;
            bool finished = false;
            try
            {
                await Runtime.RunHelper(Runtime.PrepareStart(root, trace), text => label.Text = text);
                finished = true;
            }
            catch (Exception e) { Error("Could not prepare game files.", e); }
            finally
            {
                if (trace) log = Path.Combine(data, @"launcher\logs\prepare.log");
                loading = false;
                if (finished && current == "Files") Navigate("Home");
                CheckFiles();
                if (finished && problem == null && current == "Home") play.Focus();
            }
        }

        internal void ApplyDlcStatus(string key, string state, bool chooseFile = false)
        {
            var button = Key(key);
            var label = Find<TextBlock>(key + "State");
            switch (state)
            {
                case "installed": label.Text = "Installed and verified"; break;
                case "ready": label.Text = "Ready to install"; break;
                case "missing": label.Text = "Not installed"; break;
                case "invalid": label.Text = "Invalid file"; break;
                case "multiple": label.Text = "Multiple files found"; break;
                case "damaged": label.Text = "Repair needed"; break;
                case null: label.Text = "Unchecked"; break;
                default: throw new InvalidDataException("Unknown DLC status.");
            }
            label.Foreground = state == "invalid" || state == "multiple" || state == "damaged" ? Brushes.Orange : Cyan;
            if (state == "damaged" && chooseFile) state = "browse";
            button.CommandParameter = state;
            button.Content = state == "installed" ? "Verify" : state == "damaged" ? "Repair" :
                             state == null || state == "ready" ? "Install" : "Browse…";
            button.Tag = state == "installed" ? "\uE73E" : state == "damaged" ? "\uE90F" :
                         state == null || state == "ready" ? "\uE896" : "\uE8B7";
            button.IsEnabled = state != null && !running;
        }

        async void ManageDlc(string pack = null)
        {
            if (!portable || current != "Dlc" || checking || loading || modOperation != null) return;
            var message = Find<TextBlock>("DlcMessage");
            var refresh = Key("RefreshDlc");
            running = Runtime.IsRunning();
            if (running || NeedsInstall)
            {
                ApplyDlcStatus("Dlc1", null);
                ApplyDlcStatus("Dlc2", null);
                message.Text = running ? "Close Crackdown to manage DLC." : "Install the game and Title Update 6 first.";
                refresh.IsEnabled = false;
                ShowStatus();
                return;
            }
            checking = true;
            refresh.IsEnabled = false;
            ShowStatus();
            try
            {
                string result = "", browse = null;
                if (pack != null)
                {
                    string key = pack == "dlc1" ? "Dlc1" : "Dlc2";
                    string state = (string)Key(key).CommandParameter;
                    if (state == null) return;
                    string file = null;
                    if (state != "installed" && state != "ready" && state != "damaged")
                    {
                        var dialog = new Microsoft.Win32.OpenFileDialog {
                            Title = "Choose " + Find<TextBlock>(key + "Name").Text,
                            InitialDirectory = Runtime.InputDirectory(root),
                            Filter = "DLC package or archive|*.*"
                        };
                        if (dialog.ShowDialog(Window) != true) return;
                        file = dialog.FileName;
                    }
                    Key("Dlc1").IsEnabled = Key("Dlc2").IsEnabled = false;
                    bool verify = state == "installed";
                    message.Text = verify ? "Verifying pack…" : "Installing pack…";
                    try
                    {
                        await Runtime.RunHelper(Runtime.DlcStart(root, pack, verify, file), text => message.Text = text);
                        result = Find<TextBlock>(key + "Name").Text + (verify ? " verified." : " installed.");
                    }
                    catch (Exception error)
                    {
                        result = error.Message;
                        if (state == "damaged" || state == "browse") browse = key;
                    }
                }
                ApplyDlcStatus("Dlc1", null);
                ApplyDlcStatus("Dlc2", null);
                message.Text = "Checking optional packs…";
                string first = null, second = null;
                await Runtime.RunHelper(Runtime.DlcStart(root), onAsset: line =>
                {
                    string[] fields = line.Split(' ');
                    if (fields.Length != 3) return;
                    if (fields[1] == "dlc1") first = fields[2];
                    if (fields[1] == "dlc2") second = fields[2];
                });
                if (first == null || second == null) throw new InvalidDataException("Incomplete DLC check.");
                ApplyDlcStatus("Dlc1", first, browse == "Dlc1");
                ApplyDlcStatus("Dlc2", second, browse == "Dlc2");
                message.Text = result;
            }
            catch (Exception error) { message.Text = "Could not check DLC. " + error.Message; }
            finally
            {
                checking = false;
                refresh.IsEnabled = true;
                ShowStatus();
                Poll();
            }
        }

        void ShowMod(string state, string message, string action = null,
                     string caption = "Download and install", string icon = "\uE896")
        {
            modAction = action;
            Find<TextBlock>("ModState").Text = state;
            Find<TextBlock>("ModMessage").Text = message;
            var button = Key("ModAction");
            button.Content = caption;
            button.Tag = icon;
            button.IsEnabled = action != null && !running;
        }

        internal void ApplyModStatus(string result)
        {
            var parts = (result ?? "").Split(new[] { '|' }, 2);
            if (parts.Length != 2 || String.IsNullOrWhiteSpace(parts[1]))
                throw new InvalidDataException("The launcher received an incomplete mod status.");
            switch (parts[0])
            {
                case "available": ShowMod("Ready to install", parts[1], "install"); break;
                case "unavailable": ShowMod("Unavailable", parts[1]); break;
                case "enabled": ShowMod("Enabled", parts[1], "disable", "Disable", "\uE711"); break;
                case "disabled": ShowMod("Disabled", parts[1], "enable", "Enable", "\uE8FB"); break;
                case "repair": ShowMod("Repair needed", parts[1], "install", "Reinstall"); break;
                default: throw new InvalidDataException("The launcher received an unknown mod status.");
            }
        }

        async void ManageMod(string action)
        {
            if (!portable || current != "Mods" || action == null || modOperation != null || loading || checking) return;
            if (FocusManager.GetFocusedElement(Window) == Key("ModAction")) Key("Back").Focus();
            running = Runtime.IsRunning();
            if (running)
            {
                ShowMod("Game running", "Close Crackdown to manage this mod.");
                ShowStatus();
                return;
            }
            modOperation = action == "status" ? "Checking mods" : action == "install" ? "Installing Judge Dredd" :
                           action == "disable" ? "Disabling Judge Dredd" : "Enabling Judge Dredd";
            Find<TextBlock>("ModState").Text = action == "status" ? "Checking…" : "Updating…";
            Key("ModAction").IsEnabled = false;
            var label = Find<TextBlock>("ModMessage");
            label.Text = modOperation + "…";
            ShowStatus();
            try
            {
                var command = Runtime.ModStart(root, action);
                if (!File.Exists(command.FileName) || !File.Exists(Path.Combine(root, Runtime.ModScript)))
                {
                    ShowMod("Unavailable", "Restore the support folder from the launcher ZIP to manage mods.");
                    return;
                }
                ApplyModStatus(await Runtime.RunHelper(command, text => label.Text = text));
            }
            catch (Exception error)
            {
                // An interrupted install may already have committed. Read the state before offering another action.
                ShowMod("Check required", error.Message, "status", "Check again", "\uE72C");
            }
            finally
            {
                modOperation = null;
                ShowStatus();
                Poll();
            }
        }

        async void CheckUpdates()
        {
            var button = Key("CheckUpdates");
            if (Runtime.Managed || !button.IsEnabled) return;
            var result = Find<TextBox>("UpdateResult");
            button.IsEnabled = false;
            result.Visibility = Visibility.Visible;
            result.Foreground = Cyan;
            bool restart = false;
            try
            {
                if (updateTag == null)
                {
                    result.Text = "Checking for updates…";
                    string message = await Runtime.RunHelper(Runtime.UpdateStart(root), timeout: 20000)
                        ?? "No update information received. Try again.";
                    if (message.StartsWith("update|", StringComparison.Ordinal))
                    {
                        string[] fields = message.Split('|');
                        updateTag = fields[1];
                        message = (fields.Length == 3 ? fields[2] + " " : "") + "Close the game first. Reuses unchanged files and removes obsolete package files. Keeps saves, settings, mods and assets. Run Prepare files if prompted.";
                    }
                    result.Text = message;
                    return;
                }
                if (loading || checking || modOperation != null || Runtime.IsRunning())
                    throw new InvalidOperationException("Close Crackdown and wait for other launcher tasks to finish before updating.");
                string tag = updateTag;
                updateTag = null;
                loading = updating = true;
                Window.IsEnabled = false;
                ShowStatus();
                result.Text = "Checking installed files…";
                string action = await Runtime.RunHelper(Runtime.InstallUpdateStart(root, tag), text => result.Text = text);
                if (action != "restart") throw new InvalidDataException("The updater did not confirm the restart. Please try again.");
                restart = true;
            }
            catch (Exception error)
            {
                result.Foreground = Brushes.Orange;
                result.Text = error.Message;
            }
            finally
            {
                if (updating)
                {
                    loading = updating = false;
                    Window.IsEnabled = true;
                    ShowStatus();
                }
                var caption = updateTag == null ? "Check for updates" : "Install " + updateTag + " and restart launcher";
                Find<TextBlock>("UpdateCaption").Text = caption;
                System.Windows.Automation.AutomationProperties.SetName(button, caption);
                button.ToolTip = updateTag == null ? "Check GitHub and GitLab for a newer version of The Agency Edition" : caption;
                button.IsEnabled = true;
            }
            if (restart) Window.Close();
        }

        void Open(string path)
        {
            try { Process.Start(new ProcessStartInfo(path) { UseShellExecute = true }); }
            catch (Exception e) { Error("Could not open this item.", e); }
        }

        void Launch()
        {
            if (loading || !play.IsEnabled) return;
            loading = true;
            try
            {
                var process = Runtime.Play(root, diagnostic.IsChecked == true, skipIntro: skipIntro);
                if (process == null) throw new InvalidOperationException("Windows did not return a game process.");
                log = diagnostic.IsChecked == true ? Path.Combine(game, @"logs\crackdown-7.log") : null;
                diagnostic.IsChecked = false;
                running = true;
                bool hide = minimize.IsChecked == true;
                process.Exited += delegate
                {
                    process.Dispose();
                    Window.Dispatcher.BeginInvoke(new Action(delegate
                    {
                        if (!started) return;
                        Poll();
                        if (hide && Window.WindowState == WindowState.Minimized) Window.WindowState = WindowState.Normal;
                    }));
                };
                process.EnableRaisingEvents = true;
                if (hide) Window.WindowState = WindowState.Minimized;
            }
            catch (Exception e) { loading = false; CheckFiles(); Error("Could not start Crackdown.", e); }
            finally { loading = false; ShowStatus(); }
        }

        void Error(string text, Exception error)
        {
            MessageBox.Show(text + Environment.NewLine + error.Message, "Crackdown Launcher",
                MessageBoxButton.OK, MessageBoxImage.Warning);
        }

        [STAThread]
        static int Main()
        {
            bool first;
            using (var single = new Mutex(true, @"Local\PacificCity.CrackdownLauncher", out first))
            {
                if (!first)
                {
                    MessageBox.Show("The launcher is already open.", "Crackdown Launcher");
                    return 0;
                }
                try
                {
                    var app = new Application();
                    return app.Run(new Launcher(AppDomain.CurrentDomain.BaseDirectory).Window);
                }
                catch (Exception e)
                {
                    MessageBox.Show(e.GetBaseException().Message, "Crackdown Launcher", MessageBoxButton.OK, MessageBoxImage.Error);
                    return 1;
                }
                finally { single.ReleaseMutex(); }
            }
        }
    }
}
