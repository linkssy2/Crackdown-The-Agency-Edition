using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace PacificCity
{
    internal sealed partial class Launcher
    {
        bool readingTitle, discTitle;
        string titleSource = "";
        Brush statusBackground;
        static readonly string[] Layers = { "background", "logo", "button", "glow", "header", "action", "bar" };

        // Poll only metadata. Opening an ISO or hashing Scene.xzp is necessary only on a change.
        static string MediaStamp(string assets)
        {
            if (!Directory.Exists(assets)) return "";
            var installed = Path.Combine(assets, ".installed");
            var sources = Directory.Exists(installed) ? new[] { installed } :
                File.Exists(Path.Combine(assets, "default.xex")) ? new[] { assets } :
                Directory.GetFileSystemEntries(assets);
            var stamp = new List<string>();
            foreach (string source in sources)
            {
                if ((File.GetAttributes(source) & FileAttributes.ReparsePoint) != 0) continue;
                var path = source;
                if (Directory.Exists(path))
                {
                    if (source != installed && !File.Exists(Path.Combine(path, "default.xex"))) continue;
                    path = Path.Combine(path, @"XUIFrontEnd\Scene.xzp");
                }
                else if (!path.EndsWith(".iso", StringComparison.OrdinalIgnoreCase)) continue;
                var file = new FileInfo(path);
                if (file.Exists) stamp.Add(path + "|" + file.Length + "|" + file.LastWriteTimeUtc.Ticks);
            }
            stamp.Sort(StringComparer.Ordinal);
            return String.Join("\n", stamp);
        }

        internal async Task<Dictionary<string, BitmapSource>> ReadTitle(string assets)
        {
            string payload = Path.Combine(root, portable ? @"support\payload" : "launcher");
            string python = portable ? Path.Combine(payload, @"python\python.exe") :
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                             @"Programs\Python\Python312\python.exe");
            var script = Path.Combine(payload, "title_art.py");
            if (!File.Exists(script) || !File.Exists(python)) return null;
            var command = new ProcessStartInfo(python, "-I -B \"" + script + "\" \"" + assets + "\"") {
                WorkingDirectory = root, UseShellExecute = false, CreateNoWindow = true,
                RedirectStandardOutput = true, RedirectStandardError = true
            };
            var layers = new Dictionary<string, BitmapSource>();
            await Runtime.RunHelper(command, timeout: 15000, onAsset: line => {
                int split = line.IndexOf(' ', 6);
                if (split <= 6) return;
                string name = line.Substring(6, split - 6);
                if (!Layers.Contains(name)) return;
                using (var stream = new MemoryStream(Convert.FromBase64String(line.Substring(split + 1))))
                {
                    BitmapSource image = BitmapFrame.Create(stream, BitmapCreateOptions.IgnoreColorProfile,
                                                            BitmapCacheOption.OnLoad);
                    if (name == "button" || name == "glow")
                        image = new CroppedBitmap(image, new Int32Rect(26, 13, 154, 27));
                    image.Freeze();
                    layers.Add(name, image);
                }
            });
            return layers.Count == Layers.Length ? layers : null;
        }

        async void RefreshTitle()
        {
            if (!started) return;
            if (SystemParameters.HighContrast)
            {
                titleSource = "";
                ApplyTitle(null);
                return;
            }
            if (readingTitle || running || Window.WindowState == WindowState.Minimized) return;
            readingTitle = true;
            try
            {
                string assets = Path.Combine(data, "assets");
                string stamp = await Task.Run(() => MediaStamp(assets));
                if (!started || stamp == titleSource || SystemParameters.HighContrast) return;
                Dictionary<string, BitmapSource> images = null;
                if (stamp.Length != 0)
                {
                    images = await Task.Run(() => ReadTitle(assets));
                    if (stamp != await Task.Run(() => MediaStamp(assets))) return;
                }
                if (!started || SystemParameters.HighContrast) return;
                titleSource = stamp;
                ApplyTitle(images);
            }
            catch (Exception ex)
            {
                if (!(ex is IOException || ex is UnauthorizedAccessException || ex is InvalidOperationException ||
                    ex is FormatException || ex is ArgumentException || ex is NotSupportedException ||
                    ex is TimeoutException || ex is System.ComponentModel.Win32Exception)) throw;
                // Art is optional. A failed read cannot block setup or replace its verification.
                titleSource = "";
                if (started) ApplyTitle(null);
            }
            finally { readingTitle = false; }
        }

        void SizeChoices(bool visible)
        {
            foreach (Button b in Find<StackPanel>("Choices").Children)
            {
                b.Width = visible ? 328 : 358;
                b.Height = visible ? 46 : portable ? (b == play ? 56 : 48) : (b == play ? 62 : 54);
                b.FontSize = !visible && b == play ? 28 : 23;
                b.Margin = new Thickness(0, 0, 0, visible || portable ? 8 : 12);
            }
        }

        internal void ApplyTitle(Dictionary<string, BitmapSource> images)
        {
            bool visible = images != null;
            if (!visible && !discTitle) return;
            discTitle = visible;
            foreach (string name in Layers)
            {
                string resource = "Disc" + Char.ToUpperInvariant(name[0]) + name.Substring(1);
                if (visible) Window.Resources[resource] = images[name];
                else Window.Resources.Remove(resource);
            }
            foreach (string name in new[] { "City", "DiscTitle", "GameBar", "PageStrip" })
                Find<FrameworkElement>(name).Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
            foreach (string name in new[] { "Poster", "PosterTitle", "PosterEdition", "PosterCaption" })
                Find<FrameworkElement>(name).Visibility = visible ? Visibility.Collapsed : Visibility.Visible;
            var choices = Find<StackPanel>("Choices");
            choices.HorizontalAlignment = visible ? HorizontalAlignment.Center : HorizontalAlignment.Left;
            choices.Margin = new Thickness(visible ? 0 : 81, 0, 0, 0);
            Find<Grid>("ChoiceArea").Margin = new Thickness(0, 0, 0, visible ? 101 : 89);
            var status = Find<Border>("StatusArea");
            if (statusBackground == null) statusBackground = status.Background;
            status.Background = visible ? Brushes.Transparent : statusBackground;
            status.Margin = new Thickness(0, 0, 0, visible ? 15 : 0);
            status.BorderThickness = new Thickness(0, visible ? 0 : 1, 0, 0);
            SizeChoices(visible);
            foreach (var b in choices.Children.Cast<Button>().Concat(new[] { Key("Prepare"), Key("Refresh"), Key("ModAction"),
                Key("Dlc1"), Key("Dlc2"), Key("RefreshDlc") }))
            {
                if (visible) b.Template = (ControlTemplate)Window.Resources["GameAction"];
                else b.ClearValue(Control.TemplateProperty);
            }
            Canvas.SetLeft(Find<FrameworkElement>("Marker"), visible ? 409 : 53);
            Find<FrameworkElement>("Glint").Opacity = visible ? 0 : 1;
            Window.UpdateLayout();
            Select(selection ?? play);
        }
    }
}
