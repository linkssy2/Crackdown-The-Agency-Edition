using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace PacificCity
{
    internal static class Runtime
    {
        const string Release = @"out\build\release";
        const string DiscSha256 = "7AAA7A8920D1C3C737E58CF583DEBAFE6013BE0A96BEC3EC136E5DE7E3377E5A";
        const string Dlc = @"dlc-packages\4D5307DC\00000002\";
        const string Update = @"title-update\596F9615\TU_16L61US_0000004000000.00000000001G1";
        const string Setup = @"support\payload\setup_backend.py";
        internal const string ModScript = @"support\payload\mods.py";

        internal static bool Portable(string root)
        {
            return Directory.Exists(Path.Combine(root, "game")) || File.Exists(Path.Combine(root, Setup));
        }

        internal static string GameDirectory(string root)
        {
            return Path.GetFullPath(Path.Combine(root, Portable(root) ? "game" : Release));
        }

        internal static bool Managed
        {
            get { return Environment.GetEnvironmentVariable("RECOMPLAUNCHER") == "1" ||
                !String.IsNullOrEmpty(Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA")); }
        }

        // Only player data moves. The executable, compiler and helpers always come from this installation.
        internal static string ManagedData(string root)
        {
            string path = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
            if (String.IsNullOrEmpty(path)) return null;
            const string invalid = "Choose a separate, absolute Crackdown data folder without redirects.";
            if (!Path.IsPathRooted(path) || Path.GetPathRoot(path).Length < 3)
                throw new InvalidDataException(invalid);
            var folder = new DirectoryInfo(path);
            string data = folder.FullName.TrimEnd('\\');
            string install = Path.GetFullPath(root).TrimEnd('\\') + "\\";
            const StringComparison compare = StringComparison.OrdinalIgnoreCase;
            if (folder.Parent == null || install.StartsWith(data + "\\", compare))
                throw new InvalidDataException(invalid);
            foreach (string name in new[] { "assets", "game", "support", "compiler", "payload", "linux", "lib" })
                if ((data + "\\").StartsWith(install + name + "\\", compare)) throw new InvalidDataException(invalid);
            for (var current = folder; current != null; current = current.Parent)
            {
                if (current.Exists && (current.Attributes & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException(invalid);
            }
            return data;
        }

        internal static string GameData(string root)
        {
            return ManagedData(root) ?? GameDirectory(root);
        }

        internal static string PreferencesPath(string root)
        {
            return Path.Combine(ManagedData(root) ?? root, Portable(root) ? "launcher" : @"out\launcher", "preferences.ini");
        }

        internal static bool? SkipIntroPreference(string root, string[] rows = null)
        {
            if (rows == null)
            {
                string path = PreferencesPath(root);
                if (!File.Exists(path)) return null;
                rows = File.ReadAllLines(path);
            }
            foreach (string row in rows)
            {
                if (row == "skip_intro=1") return true;
                if (row == "skip_intro=0") return false;
            }
            return null;
        }

        // Display the existing top-level game option until the user chooses a launcher override.
        internal static bool SkipIntroDefault(string root)
        {
            string path = Path.Combine(GameData(root), "settings.toml");
            if (!File.Exists(path)) return true;
            foreach (string row in File.ReadLines(path))
            {
                string line = row.Split('#')[0].Trim();
                if (line.StartsWith("[", StringComparison.Ordinal)) break;
                int eq = line.IndexOf('=');
                if (eq > 0 && line.Substring(0, eq).Trim() == "skip_intro")
                    return line.Substring(eq + 1).Trim() != "false";
            }
            return true;
        }

        internal static string InputDirectory(string root)
        {
            string data = ManagedData(root);
            if (data != null) return Path.Combine(data, "assets");
            string assets = Path.Combine(root, "assets");
            // Match FindGame's side-by-side installation fallback only for an empty package.
            if (Portable(root) && File.Exists(Path.Combine(assets, "SETUP.txt")) &&
                !Directory.Exists(Path.Combine(assets, ".installed")) && !File.Exists(Path.Combine(assets, ".installed")) &&
                !File.Exists(Path.Combine(assets, "default.xex")))
            {
                string parent = Path.GetFullPath(Path.Combine(root, "..", "assets"));
                foreach (string entry in Directory.EnumerateFileSystemEntries(assets))
                {
                    string name = Path.GetFileName(entry);
                    if (name != "SETUP.txt" && name != ".crackdown-ready-v3.json" && name != ".crackdown-ready.json")
                        return assets;
                }
                if (File.Exists(Path.Combine(parent, "default.xex")) ||
                    File.Exists(Path.Combine(parent, @".installed\default.xex"))) return parent;
            }
            return assets;
        }

        static string AssetDirectory(string root)
        {
            string assets = InputDirectory(root);
            string installed = Path.Combine(assets, ".installed");
            return Portable(root) && Directory.Exists(installed) ? installed : assets;
        }

        static bool Matches(string path, string hash)
        {
            using (var sha = SHA256.Create())
            using (var stream = File.OpenRead(path))
                return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "") == hash;
        }

        internal static string PackageState(string path, int bytes, string hash)
        {
            try
            {
                var file = new FileInfo(path);
                if (file.Length != bytes) return "Check size";
                return Matches(path, hash) ? "Verified" : "Hash mismatch";
            }
            catch (FileNotFoundException) { return "Not installed"; }
            catch (DirectoryNotFoundException) { return "Not installed"; }
            catch (IOException) { return "Read error"; }
            catch (UnauthorizedAccessException) { return "Access denied"; }
        }

        internal static string CheckCompatibility(string game, bool update, bool dlc)
        {
            if (dlc && !update)
                return "The installed DLC requires Title Update 6. Restore the update, then refresh.";
            if (update && !SupportsUpdate(game))
                return "Install the TU6 game build, then refresh. This build only supports the base game.";
            return null;
        }

        internal static string CheckPackages(string root, Action<string, string> display = null)
        {
            string assets = AssetDirectory(root);
            bool required = Portable(root);
            string problem = null;
            bool update = false, dlc = false;
            foreach (var pack in new[] {
                new { Name = "Title Update 6", Path = Update,
                    Bytes = 2453504, Hash = "3C544A9815AEF625E4F79B49998B7A8454A37B52B8854C94568FA1AD7BEE28A1" },
                new { Name = "Free-For-All Pack", Path = Dlc + "AA10729E62721B4EAF674486684E31CD9B94AC4F4D",
                    Bytes = 92962816, Hash = "1764E9E8F3444D601E052D802AA1FCE0512A15E2C3A9C2CE4ADD9F9659082E5D" },
                new { Name = "Four-Play Pack", Path = Dlc + "E4DDBC100F97B6954B84E82ED807E79B5A4314C04D",
                    Bytes = 9089024, Hash = "110996DEB33DE3EAC903785AAF0773C3316592EACE0391F546A146FA8048687E" }
            })
            {
                // Portable setup and Play depend only on TU6. The DLC page checks add-ons separately.
                if (required && pack.Path != Update) continue;
                string state = PackageState(Path.Combine(assets, pack.Path), pack.Bytes, pack.Hash);
                if (display != null) display(pack.Name, state);
                if (state == "Not installed" && !required) continue;
                if (state != "Verified" && problem == null)
                    problem = "Restore " + pack.Name + " in the assets folder, then " +
                        (required ? "select Prepare files." : "refresh.");
                if (pack.Path == Update) update = true;
                else dlc = true;
            }
            return problem ?? CheckCompatibility(GameDirectory(root), update, dlc);
        }

#if LAUNCHER_TESTING
        internal static bool AssumeGameClosed;
#endif
        internal static bool IsRunning()
        {
#if LAUNCHER_TESTING
            if (AssumeGameClosed) return false;
#endif
            var games = Process.GetProcessesByName("Crackdown");
            foreach (var game in games) game.Dispose();
            return games.Length != 0;
        }

        internal static bool SupportsUpdate(string game)
        {
            // A fresh compiler installation can build the update DLL on first use.
            var dll = new FileInfo(Path.Combine(ManagedData(Path.GetDirectoryName(game)) ?? game, "Crackdown.update.dll"));
            if (dll.Exists && dll.Length > 0) return true;
            string config = Path.Combine(game, @"compiler\config\game.toml");
            return File.Exists(Path.Combine(game, @"compiler\xex_recomp.exe")) &&
                File.Exists(config) && File.ReadAllText(config).Contains("e50e6ae5019b7b5bbf9a17837d3c814f8defae22");
        }

        internal static string Verify(string root, Action<string, string> display = null)
        {
            bool canInstall;
            return Verify(root, display, out canInstall);
        }

        internal static string Verify(string root, Action<string, string> display, out bool canInstall)
        {
            canInstall = false;
            try
            {
                // Report each package even when the installed host still needs an update.
                string packageProblem = CheckPackages(root, display);
                bool portable = Portable(root);
                string game = GameDirectory(root);
                string folderName = portable ? "game" : "release";
                foreach (string name in new[] { "Crackdown.exe", "Crackdown.dll", "avcodec-62.dll",
                    "avutil-60.dll", "swresample-6.dll", "dxcompiler.dll", "dxil.dll" })
                {
                    if (portable && name == "Crackdown.dll") continue;
                    var file = new FileInfo(Path.Combine(game, name));
                    if (!file.Exists || file.Length == 0)
                        return "Restore " + name + " in the " + folderName + " folder, then refresh.";
                }
                string data = ManagedData(root);
                var profile = new DirectoryInfo(Path.Combine(data ?? game, "hdd7"));
                var marker = new FileInfo(Path.Combine(profile.FullName, "profile.bin"));
                // The portable host creates profile 7 on first launch. Never ship a personal save.
                if ((!portable && (!profile.Exists || !marker.Exists)) ||
                    (profile.Exists && (profile.Attributes & FileAttributes.ReparsePoint) != 0) ||
                    (marker.Exists && (marker.Attributes & FileAttributes.ReparsePoint) != 0) ||
                    File.Exists(profile.FullName) || Directory.Exists(marker.FullName))
                    return "Check the hdd7 save folder and its profile.bin in the " + (data == null ? folderName : "data") + " folder.";

                // XEXRecomp chooses the nearest assets directory above the executable.
                foreach (string folder in portable ? new[] { "game" } : new[] { Release, @"out\build", "out" })
                    if (data == null && Directory.Exists(Path.Combine(root, folder, "assets")))
                        return "Another assets folder in " + folder + " hides the project's game files.";
                if (portable)
                {
                    canInstall = true;
                    var ready = new FileInfo(Path.Combine(data ?? root, @"assets\.crackdown-ready-v3.json"));
                    if (File.Exists(Path.Combine(data ?? root, @"support\.prepare-required")) ||
                        !ready.Exists || ready.Length == 0 || (ready.Attributes & FileAttributes.ReparsePoint) != 0)
                        return "Select Prepare files to build this version from the game and Title Update 6 in assets.";
                    var module = new FileInfo(Path.Combine(data ?? game, "Crackdown.update.dll"));
                    if (!module.Exists || module.Length == 0 || (module.Attributes & FileAttributes.ReparsePoint) != 0)
                        return "Select Prepare files to rebuild Crackdown.update.dll.";
                }
                string assets = AssetDirectory(root);
                foreach (string name in new[] { "default.xex", "global.dff", "fullcity.dff",
                    "fullcity_0100_EnvironmentBlocks.dff", @"Streaming\global.resblock",
                    @"Streaming\fullcity.resblock", @"Streaming\fullcity_0100_EnvironmentBlocks.resblock",
                    @"XUIFrontEnd\scene.xzp", @"crowd\crowdConcat.ccf" })
                {
                    var file = new FileInfo(Path.Combine(assets, name));
                    if (!file.Exists || file.Length == 0)
                        return portable && name == "default.xex" ?
                            "Put the game and Title Update 6 in assets, then select Prepare files." :
                            "Restore " + name + " in the assets folder, then " + (portable ? "select Prepare files." : "refresh.");
                }
                if (!Matches(Path.Combine(assets, "default.xex"), DiscSha256))
                    return "The game version does not match this build. Restore the original disc's default.xex.";
                return packageProblem;
            }
            catch (IOException error) { return "Check the game files and refresh. " + error.Message; }
            catch (UnauthorizedAccessException error) { return "Check folder access and refresh. " + error.Message; }
        }

        internal static ProcessStartInfo ScanStart(string root)
        {
            return PythonStart(root, Setup + " scan");
        }

        internal static ProcessStartInfo PrepareStart(string root, bool diagnostic = false)
        {
            return PythonStart(root, Setup + " prepare" + (diagnostic ? " --diagnostic" : ""));
        }

        internal static ProcessStartInfo DlcStart(string root, string pack = null, bool verify = false, string file = null)
        {
            if (pack == null) return PythonStart(root, Setup + " scan-dlc");
            if (pack != "dlc1" && pack != "dlc2") throw new ArgumentException("Unknown DLC pack.");
            return PythonStart(root, Setup + (verify ? " verify-dlc " : " install-dlc ") + pack +
                (file == null ? "" : " " + PathOption("--file", file)));
        }

        // .NET Framework has no ArgumentList. Escape trailing slashes before the closing quote.
        static string PathOption(string option, string path)
        {
            if (String.IsNullOrWhiteSpace(path) || path.IndexOfAny(new[] { '"', '\r', '\n', '\0' }) >= 0)
                throw new ArgumentException("Expected a file or folder for " + option + ".");
            path = Path.GetFullPath(path);
            return "\"" + option + "=" + path + new string('\\', path.Length - path.TrimEnd('\\').Length) + "\"";
        }

        internal static ProcessStartInfo RecompStart(string root, string[] args)
        {
            const string usage = "Use prepare [--game=<path>] [--tu=<path>] [--dlc1=<path>] [--dlc2=<path>] or launch.";
            if (args.Length == 0 || (args[0] != "prepare" && (args[0] != "launch" || args.Length != 1)))
                throw new ArgumentException(usage);
            string command = Setup + " " + PathOption("--root", root) + " --recomplauncher " + args[0];
            var options = new HashSet<string>(StringComparer.Ordinal) { "--game", "--tu", "--dlc1", "--dlc2" };
            for (int i = 1; i < args.Length; i++)
            {
                int split = args[i].IndexOf('=');
                if (split < 1 || !options.Remove(args[i].Substring(0, split))) throw new ArgumentException(usage);
                // Some manager versions pass empty paths for skipped optional prompts.
                if (args[i] == "--dlc1=" || args[i] == "--dlc2=") continue;
                command += " " + PathOption(args[i].Substring(0, split), args[i].Substring(split + 1));
            }
            return PythonStart(root, command);
        }

        // Forward the protocol verbatim, including wrong-input and progress lines.
        // Drain both pipes during the run so a verbose compiler cannot block setup.
        internal static int RunRecomp(ProcessStartInfo command, TextWriter output, TextWriter errors)
        {
            using (var helper = Process.Start(command))
            {
                if (helper == null) throw new InvalidOperationException("Windows could not start the launcher helper.");
                var stderr = Task.Run(() => Forward(helper.StandardError, errors));
                Forward(helper.StandardOutput, output);
                helper.WaitForExit();
                stderr.GetAwaiter().GetResult();
                return helper.ExitCode;
            }
        }

        static void Forward(TextReader reader, TextWriter writer)
        {
            string line;
            while ((line = reader.ReadLine()) != null)
            {
                writer.WriteLine(line);
                writer.Flush();
            }
        }

        internal static ProcessStartInfo UpdateStart(string root)
        {
            if (Managed) throw new InvalidOperationException("RecompLauncher manages updates for this installation.");
            return PythonStart(root, @"support\payload\check_updates.py");
        }

        internal static ProcessStartInfo InstallUpdateStart(string root, string tag)
        {
            if (Managed) throw new InvalidOperationException("RecompLauncher manages updates for this installation.");
            if (tag == null || !System.Text.RegularExpressions.Regex.IsMatch(tag, @"\Av?[0-9]{1,6}(\.[0-9]{1,6}){1,2}\z"))
                throw new InvalidDataException("The launcher received an invalid update version.");
            using (var launcher = Process.GetCurrentProcess())
                return PythonStart(root, @"support\payload\incremental.py --install " + tag +
                    " --wait-pid " + launcher.Id.ToString(CultureInfo.InvariantCulture));
        }

        internal static ProcessStartInfo ModStart(string root, string action)
        {
            if (action != "status" && action != "install" && action != "enable" && action != "disable")
                throw new ArgumentException("Unknown mod action.", "action");
            return PythonStart(root, ModScript + " " + action);
        }

        static ProcessStartInfo PythonStart(string root, string arguments)
        {
            var start = new ProcessStartInfo(Path.Combine(root, @"support\payload\python\python.exe"),
                "-B " + arguments) {
                WorkingDirectory = root, UseShellExecute = false, CreateNoWindow = true,
                RedirectStandardOutput = true, RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8
            };
            start.EnvironmentVariables["PYTHONIOENCODING"] = "utf-8";
            start.EnvironmentVariables["PYTHONUNBUFFERED"] = "1";
            string data = ManagedData(root);
            if (data != null) start.EnvironmentVariables["RECOMPLAUNCHER_DATA"] = data;
            return start;
        }

        internal static string ProgressText(string line)
        {
            string[] fields = line.Split(new[] { ' ' }, 3);
            double value;
            if (fields.Length != 3 || fields[0] != "progress" ||
                !Double.TryParse(fields[1], NumberStyles.Float, CultureInfo.InvariantCulture, out value) ||
                !(value >= 0 && value <= 1)) return null;
            return Math.Round(value * 100) + "%  " + fields[2];
        }

        internal static async Task<string> RunHelper(ProcessStartInfo command, Action<string> showProgress = null,
                                                      int timeout = Timeout.Infinite, Action<string> onAsset = null)
        {
            using (var helper = Process.Start(command))
            {
                if (helper == null) throw new InvalidOperationException("Windows could not start the launcher helper.");
                var exit = Task.Run(() => {
                    if (helper.WaitForExit(timeout)) return;
                    try { helper.Kill(); } catch (InvalidOperationException) { }
                    throw new TimeoutException("The update check timed out. Try again.");
                });
                var errors = helper.StandardError.ReadToEndAsync();
                string line, result = null;
                while ((line = await helper.StandardOutput.ReadLineAsync()) != null)
                {
                    string progress = ProgressText(line);
                    if (onAsset != null && line.StartsWith("asset ", StringComparison.Ordinal)) onAsset(line);
                    else if (progress != null && showProgress != null) showProgress(progress);
                    else if (!String.IsNullOrWhiteSpace(line)) result = line.Trim();
                }
                await exit;
                string detail = (await errors).Trim();
                if (helper.ExitCode != 0)
                    throw new InvalidOperationException(detail.Length > 0 ? detail :
                        result ?? "Launcher helper exited with code " + helper.ExitCode + ".");
                return result;
            }
        }

        internal static ProcessStartInfo GameStart(string root, bool diagnostic, bool? skipIntro = null)
        {
            string dir = GameDirectory(root);
            string data = ManagedData(root);
            var start = new ProcessStartInfo(Path.Combine(dir, "Crackdown.exe"), "--instance 7") {
                WorkingDirectory = data ?? dir, UseShellExecute = false
            };
            // Only the game child gets the production settings. Do not inherit test sessions or input scripts.
            var env = start.EnvironmentVariables;
            if (data != null) env["RECOMPLAUNCHER_DATA"] = data;
            var keys = new string[env.Count];
            env.Keys.CopyTo(keys, 0);
            foreach (string key in keys)
                if (key.StartsWith("XEX_", StringComparison.OrdinalIgnoreCase) ||
                    key.StartsWith("REXLIVELESS_", StringComparison.OrdinalIgnoreCase)) env.Remove(key);
            foreach (string key in new[] { "SDL_AUDIO_DRIVER", "SDL_AUDIODRIVER" })
                if (String.Equals(env[key], "dummy", StringComparison.OrdinalIgnoreCase)) env.Remove(key);
            env["XEX_LANE_VERTEX_REUSE"] = "0";
            env["XEX_TILED_BATCH"] = "0";
            env["XEX_RENDER_COMBINED"] = "1";
            env["XEX_FULL_SCREEN_WORLD"] = "1";
            env["XEX_FULL_HEIGHT_WORLD"] = "1";
            env["XEX_WORLD_RESOLVE_PAIR"] = "1";
            env["XEX_BATCH_VERTEX_COPIES"] = "ahead";
            env["XEX_STATIC_MESH"] = "1";
            env["XEX_STATIC_SHADOW"] = "0";
            env["XEX_SMALL_CITY"] = "wide";
            skipIntro = skipIntro ?? SkipIntroPreference(root);
            if (skipIntro.HasValue) env["XEX_SKIP_INTRO"] = skipIntro.Value ? "1" : "0";
            env["XEX_DIAGNOSTICS"] = diagnostic ? "1" : "0";
            if (diagnostic) env["XEX_HITCH_TRACE"] = "1";
            return start;
        }

        internal static ProcessStartInfo StartCommand(string root, bool diagnostic, bool shortcut, bool? skipIntro = null)
        {
            string error = Verify(root);
            // The calling process already holds the game lock. Verify the managed
            // receipt without taking a second lock or rebuilding anything.
            if (error == null && Managed && Portable(root) &&
                RunRecomp(PythonStart(root, Setup + " ready"), TextWriter.Null, TextWriter.Null) != 0)
                error = "Select Prepare files to rebuild Crackdown for this version.";
            if (error == null) return GameStart(root, diagnostic, skipIntro);
            if (shortcut && Portable(root))
                return new ProcessStartInfo(Path.Combine(root, "Crackdown Launcher.exe")) {
                    WorkingDirectory = root, UseShellExecute = false
                };
            throw new InvalidOperationException(error);
        }

        internal static Process Play(string root, bool diagnostic, bool shortcut = false, bool? skipIntro = null)
        {
            using (var gate = new Mutex(false, @"Local\XEXRecomp.Crackdown.TestLaunch"))
            {
                bool acquired;
                try { acquired = gate.WaitOne(0); }
                catch (AbandonedMutexException) { acquired = true; }
                if (!acquired) throw new InvalidOperationException("Another game launch is in progress.");
                try
                {
                    if (IsRunning()) throw new InvalidOperationException("Crackdown is already running.");
                    return Process.Start(StartCommand(root, diagnostic, shortcut, skipIntro));
                }
                finally { gate.ReleaseMutex(); }
            }
        }
    }
}
