using System;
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
    internal sealed class Launcher
    {
        readonly string root, game, preferences;
        readonly bool portable;
        internal readonly Window Window;
        readonly Button play;
        readonly CheckBox quiet, diagnostic, minimize;
        readonly DispatcherTimer watch = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
        readonly DispatcherTimer controller = new DispatcherTimer();
        readonly ButtonBase[] actions;
        int padIndex = -1;
        bool armed, lastPad;
        InputKey lastKey, mappedKey;
        long lastInput;
        string log;
        string current = "Home", problem;
        bool running, playing, loading, started;
        Button selection;
        static readonly SolidColorBrush Cyan = new SolidColorBrush(Color.FromRgb(117, 222, 255));
        static readonly SolidColorBrush Muted = new SolidColorBrush(Color.FromRgb(176, 204, 233));

        internal T Find<T>(string name) where T : FrameworkElement { return (T)Window.FindName(name); }
        Button Key(string name) { return Find<Button>(name); }
        internal Launcher(string basePath)
        {
            root = basePath;
            game = Runtime.GameDirectory(root);
            portable = Runtime.Portable(root);
            preferences = Path.Combine(root, portable ? "launcher" : @"out\launcher", "preferences.ini");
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
            actions = new ButtonBase[] { play, Key("Files"), Key("Options"), Key("Back"),
                quiet, minimize, diagnostic, Key("CheckUpdates"), Key("Prepare"), Key("Refresh"),
                Key("Folder"), Key("Log"), Key("Minimize"), Key("Close") };
            LoadPreferences();
            quiet.Click += delegate { UpdateMotion(); SavePreferences(); };
            minimize.Click += delegate { SavePreferences(); };
            diagnostic.Click += delegate { ShowStatus(); };
            play.Click += delegate { Launch(); };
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
                Key("Refresh").Width = 252;
                Key("Prepare").Visibility = Visibility.Visible;
                Key("Prepare").Click += delegate { PrepareFiles(); };
                Key("CheckUpdates").Visibility = Visibility.Visible;
                Key("CheckUpdates").Click += delegate { CheckUpdates(); };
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
                UpdateMotion();
                (play.IsEnabled ? play : Key("Files")).Focus();
            };
            Window.StateChanged += delegate { UpdateMotion(); };
            Window.Activated += delegate
            {
                if (!started) return;
                Poll();
                UpdateMotion();
            };
            Window.Deactivated += delegate { UpdateMotion(); };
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
            if (e.PropertyName == "ClientAreaAnimation" || e.PropertyName == "HighContrast") UpdateMotion();
        }

        void LoadPreferences()
        {
            if (!File.Exists(preferences)) return;
            try
            {
                var rows = File.ReadAllLines(preferences);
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
                File.WriteAllLines(temp, new[] { "reduce_motion=" + (quiet.IsChecked == true ? "1" : "0"),
                                              "minimize=" + (minimize.IsChecked == true ? "1" : "0") });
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
            double top = button.TranslatePoint(new Point(0, button.ActualHeight * .5), Find<Grid>("Home")).Y - 9;
            double last = Canvas.GetTop(marker);
            marker.BeginAnimation(Canvas.TopProperty, null);
            Canvas.SetTop(marker, top);
            if (playing && top != last)
                marker.BeginAnimation(Canvas.TopProperty, new DoubleAnimation(last, top, TimeSpan.FromMilliseconds(160)) {
                    EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }, FillBehavior = FillBehavior.Stop });
        }

        internal void Navigate(string page)
        {
            bool main = page == "Home";
            var home = Find<Grid>("Home");
            var panel = Find<Grid>("Panel");
            home.Visibility = main ? Visibility.Visible : Visibility.Collapsed;
            panel.Visibility = main ? Visibility.Collapsed : Visibility.Visible;
            play.IsDefault = main;
            foreach (string key in new[] { "Options", "Files" })
                Find<FrameworkElement>(key+"Page").Visibility = key == page ? Visibility.Visible : Visibility.Collapsed;
            var old = current;
            current = page;
            if (main)
            {
                home.UpdateLayout();
                var pick = old != "Home" ? Key(old) : play;
                if (pick.IsEnabled) pick.Focus();
                Select(pick);
            }
            else
            {
                Find<TextBlock>("Heading").Text = Key(page).Content.ToString();
                if (page == "Files" && !loading) CheckFiles();
                Key("Back").Focus();
            }
            if (portable) ShowStatus();
            if (playing) (main ? home : panel).BeginAnimation(UIElement.OpacityProperty,
                new DoubleAnimation(.3, 1, TimeSpan.FromMilliseconds(180)) { FillBehavior = FillBehavior.Stop });
        }

        void Poll()
        {
            if (loading) return;
            bool active = Runtime.IsRunning();
            if (active == running) return;
            running = active;
            CheckFiles();
        }

        string FolderPath()
        {
            return portable && current == "Files" ? Runtime.InputDirectory(root) : game;
        }

        void ShowStatus()
        {
            UpdateController();
            string status = running ? "Game running" : loading ? "Preparing files" : problem != null ? "Check game files" :
                            diagnostic.IsChecked == true ? "Diagnostic run ready" : "Ready to play";
            play.IsEnabled = problem == null && !running && !loading;
            play.Content = running ? "Playing" : "Play";
            play.Tag = running ? "\uE7FC" : "\uE768";
            Find<FrameworkElement>("Glint").Visibility = playing && play.IsEnabled ? Visibility.Visible : Visibility.Hidden;
            Find<TextBlock>("Status").Text = status;
            Find<System.Windows.Shapes.Ellipse>("Signal").Fill = running ? Cyan : problem != null ? Brushes.Orange :
                new SolidColorBrush(Color.FromRgb(76, 249, 192));
            Key("Log").Visibility = File.Exists(log) ? Visibility.Visible : Visibility.Collapsed;
            Key("Folder").IsEnabled = Directory.Exists(FolderPath());
            Key("Refresh").IsEnabled = !loading;
            Key("Prepare").IsEnabled = !running && !loading;
        }

        void Package(string label, string state)
        {
            var row = new DockPanel { Margin = new Thickness(0, 0, 14, 9) };
            var value = new TextBlock { Text = state, Foreground = state == "Verified" ? Cyan : Muted, FontSize = 15 };
            DockPanel.SetDock(value, Dock.Right);
            row.Children.Add(value);
            row.Children.Add(new TextBlock { Text = label, FontSize = 17 });
            Find<StackPanel>("Packages").Children.Add(row);
        }

        void CheckFiles()
        {
            Find<StackPanel>("Packages").Children.Clear();
            problem = Runtime.Verify(root, Package);
            running = Runtime.IsRunning();
            var label = Find<TextBlock>("GameState");
            label.Text = problem ?? "Disc executable verified. Ready for profile 7.";
            label.ToolTip = label.Text;
            ShowStatus();
        }

        async void PrepareFiles()
        {
            if (loading) return;
            if (Runtime.IsRunning()) { CheckFiles(); return; }
            loading = true;
            var label = Find<TextBlock>("GameState");
            bool trace = diagnostic.IsChecked == true;
            diagnostic.IsChecked = false;
            log = null;
            ShowStatus();
            label.Text = "Checking files in assets…";
            label.ToolTip = null;
            try
            {
                await Runtime.RunHelper(Runtime.PrepareStart(root, trace), text => label.Text = text);
            }
            catch (Exception e) { Error("Could not prepare game files.", e); }
            finally
            {
                if (trace) log = Path.Combine(root, @"launcher\logs\prepare.log");
                loading = false;
                CheckFiles();
            }
        }

        async void CheckUpdates()
        {
            var button = Key("CheckUpdates");
            var result = Find<TextBox>("UpdateResult");
            button.IsEnabled = false;
            result.Visibility = Visibility.Visible;
            result.Foreground = Cyan;
            result.Text = "Checking for updates…";
            try
            {
                result.Text = await Runtime.RunHelper(Runtime.UpdateStart(root), timeout: 20000)
                    ?? "No update information received. Try again.";
            }
            catch (Exception error)
            {
                result.Foreground = Brushes.Orange;
                result.Text = error.Message;
            }
            finally { button.IsEnabled = true; }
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
                var process = Runtime.Play(root, diagnostic.IsChecked == true);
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
            catch (Exception e) { CheckFiles(); Error("Could not start Crackdown.", e); }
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
