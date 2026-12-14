using System;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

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

        [STAThread]
        static int Main(string[] args)
        {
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
            try
            {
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
                var test = Path.Combine(previews, "isolated-"+Guid.NewGuid().ToString("N"));
                var browser = new Launcher(test);
                Check(!browser.Find<Button>("Play").IsEnabled, "missing game should disable Play");
                Check(browser.Find<StackPanel>("Packages").Children.Cast<DockPanel>().All(
                    row => ((TextBlock)row.Children[0]).Text == "Not installed"), "missing optional content");
                browser.Navigate("Options");
                var quiet = browser.Find<CheckBox>("Quiet");
                quiet.IsChecked = true;
                quiet.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                browser.Find<CheckBox>("Diagnostic").IsChecked = true;
                browser.Window.Close();
                var reopen = new Launcher(test);
                Check(reopen.Find<CheckBox>("Quiet").IsChecked == true, "motion preference");
                Check(reopen.Find<CheckBox>("Diagnostic").IsChecked == false, "diagnostic preference");
                reopen.Window.Close();
                File.Delete(Path.Combine(test, @"out\launcher\preferences.ini"));
                foreach (string sub in new[] { @"out\launcher", "out" })
                    Directory.Delete(Path.Combine(test, sub));
                Directory.CreateDirectory(Path.Combine(test, "game"));
                Directory.CreateDirectory(Path.Combine(test, "assets"));
                Directory.CreateDirectory(Path.Combine(test, @"launcher\logs"));
                File.WriteAllText(Path.Combine(test, @"launcher\logs\prepare.log"), "fixture");
                var portable = new Launcher(test);
                portable.Navigate("Files");
                Render(portable, Path.Combine(previews, "portable-files.png"));
                var prepare = portable.Find<Button>("Prepare");
                refresh = portable.Find<Button>("Refresh");
                Check(prepare.Visibility == Visibility.Visible && prepare.IsEnabled == !Runtime.IsRunning() &&
                    !portable.Find<Button>("Play").IsEnabled, "portable setup and play guards");
                Check(portable.Find<Button>("Log").Visibility == Visibility.Collapsed && portable.Find<Button>("Folder").IsEnabled,
                    "old setup log visible or missing assets folder");
                Check(prepare.TranslatePoint(new Point(prepare.ActualWidth, 0), refresh).X < 0 &&
                    refresh.TranslatePoint(new Point(0, refresh.ActualHeight), portable.Find<Grid>("Surface")).Y < 637,
                    "portable controls overlap");
                portable.Navigate("Options");
                var updates = portable.Find<Button>("CheckUpdates");
                var status = portable.Find<TextBox>("UpdateResult");
                Check(updates.Visibility == Visibility.Visible && updates.IsEnabled && status.IsReadOnly,
                    "portable update check");
                status.Visibility = Visibility.Visible;
                status.Text = "Update checks will be available after the first GitHub release.";
                Render(portable, Path.Combine(previews, "portable-options.png"));
                status.Text = new string('X', 250);
                portable.Find<Grid>("Surface").UpdateLayout();
                Check(status.TranslatePoint(new Point(0, status.ActualHeight), portable.Find<Grid>("Surface")).Y < 637 &&
                    status.ExtentHeight > status.ViewportHeight, "long update information hidden by footer");
                Check(portable.Find<Button>("Log").Visibility == Visibility.Collapsed, "setup log shown as game log");
                portable.Find<CheckBox>("Quiet").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                portable.Window.Close();
                Check(File.Exists(Path.Combine(test, @"launcher\preferences.ini")), "portable preference location");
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
