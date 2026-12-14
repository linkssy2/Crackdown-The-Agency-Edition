using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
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
                if ((e.Key == System.Windows.Input.Key.Escape || e.Key == System.Windows.Input.Key.Back) && current != "Home")
                {
                    Navigate("Home");
                    e.Handled = true;
                }
            };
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
                SystemParameters.StaticPropertyChanged -= EnvironmentChanged;
            };
            CheckFiles();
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
