using System;
using System.IO;

namespace PacificCity
{
    internal static class RuntimeTests
    {
        static void Check(bool ok, string message)
        {
            if (!ok) throw new InvalidOperationException("Runtime test failed. " + message);
        }

        static void Stub(string dir, string name)
        {
            var file = Path.Combine(dir, name);
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            File.WriteAllText(file, "fixture");
        }

        const string UpdatePath = @"title-update\596F9615\TU_16L61US_0000004000000.00000000001G1";

        static void OptionalDlc(string root)
        {
            string source = Path.Combine(Directory.GetCurrentDirectory(), "assets");
            string installed = Path.Combine(Runtime.InputDirectory(root), ".installed");
            foreach (string path in new[] { "global.dff", "fullcity.dff", "fullcity_0100_EnvironmentBlocks.dff",
                @"Streaming\global.resblock", @"Streaming\fullcity.resblock", @"Streaming\fullcity_0100_EnvironmentBlocks.resblock",
                @"XUIFrontEnd\scene.xzp", @"crowd\crowdConcat.ccf" }) Stub(installed, path);
            File.Copy(Path.Combine(source, "default.xex"), Path.Combine(installed, "default.xex"), true);
            const string dlc = @"dlc-packages\4D5307DC\00000002\";
            var packs = new[] { dlc + "AA10729E62721B4EAF674486684E31CD9B94AC4F4D",
                                dlc + "E4DDBC100F97B6954B84E82ED807E79B5A4314C04D" };
            Directory.CreateDirectory(Path.Combine(installed, dlc));
            foreach (var path in packs) File.Delete(Path.Combine(installed, path));
            Check(Runtime.Verify(root).Contains("Title Update 6"), "missing or invalid TU6 must block Play");
            Directory.CreateDirectory(Path.GetDirectoryName(Path.Combine(installed, UpdatePath)));
            File.Copy(Path.Combine(source, UpdatePath), Path.Combine(installed, UpdatePath), true);
            foreach (int mask in new[] { 0, 1, 3, 2 })
            {
                for (int i = 0; i < packs.Length; i++)
                {
                    string target = Path.Combine(installed, packs[i]);
                    if ((mask & (1 << i)) == 0) File.Delete(target);
                    else if (!File.Exists(target)) File.Copy(Path.Combine(source, packs[i]), target);
                }
                Check(Runtime.Verify(root) == null, "optional DLC blocked launch with mask " + mask);
                if (!Runtime.Managed)
                    Check(Runtime.StartCommand(root, false, true).FileName == Path.Combine(root, @"game\Crackdown.exe"),
                        "Play shortcut sent a prepared game back to setup");
            }
            Stub(installed, packs[1]);
            Check(Runtime.Verify(root) == null, "damaged optional pack blocked base startup");
        }

        static void RecompFixture(string root, string data)
        {
            string oldMode = Environment.GetEnvironmentVariable("RECOMPLAUNCHER");
            string oldData = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
            try
            {
                Environment.SetEnvironmentVariable("RECOMPLAUNCHER", "1");
                foreach (string bad in new[] { "relative", root, Path.Combine(root, "game"), Path.GetDirectoryName(root) })
                {
                    Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", bad);
                    bool rejected = false;
                    try { Runtime.GameData(root); }
                    catch (InvalidDataException) { rejected = true; }
                    Check(rejected, "unsafe data path accepted");
                }
                foreach (string folder in new[] { null, data })
                {
                    Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", folder);
                    if (folder != null) Environment.SetEnvironmentVariable("RECOMPLAUNCHER", null);
                    int blocked = 0;
                    try { Runtime.UpdateStart(root); } catch (InvalidOperationException) { ++blocked; }
                    try { Runtime.InstallUpdateStart(root, "v1.2.3"); } catch (InvalidOperationException) { ++blocked; }
                    Check(Runtime.Managed && blocked == 2, "managed update helper enabled");
                }
                Check(Runtime.StartCommand(root, false, true).FileName == Path.Combine(root, "Crackdown Launcher.exe") &&
                    !Directory.Exists(data), "fresh managed shortcut must select setup without reusing installation data");
                Check(Runtime.InputDirectory(root) == Path.Combine(data, "assets") &&
                    Runtime.PreferencesPath(root) == Path.Combine(data, @"launcher\preferences.ini"), "managed paths");
                Stub(data, @"assets\.crackdown-ready-v3.json");
                Check(Runtime.Verify(root).Contains("Crackdown.update.dll"), "standalone TU6 leaked into managed profile");
                Stub(data, "Crackdown.update.dll");
                Stub(data, @"assets\.installed\default.xex");
                Check(Runtime.Verify(root).Contains("global.dff"), "managed installed disc was ignored");
                OptionalDlc(root);
                Check(Runtime.DlcStart(root, "dlc1").EnvironmentVariables["RECOMPLAUNCHER_DATA"] == data,
                    "managed DLC helper ignored the profile");
                Stub(data, @"support\.prepare-required");
                Check(Runtime.Verify(root).Contains("Prepare files"), "managed preparation requirement ignored");
                Stub(data, "hdd7");
                Check(Runtime.Verify(root).Contains("hdd7"), "invalid managed profile ignored");
                File.WriteAllText(Path.Combine(data, "settings.toml"), "skip_intro=false\n");
                var game = Runtime.GameStart(root, false);
                Check(game.FileName == Path.Combine(root, @"game\Crackdown.exe") && game.WorkingDirectory == data &&
                    game.EnvironmentVariables["RECOMPLAUNCHER_DATA"] == data && !Runtime.SkipIntroDefault(root),
                    "managed game, settings or working directory");
                foreach (var bad in new[] { new[] { "launch", "--dry-run" }, new[] { "scan" },
                    new[] { "prepare", "--game=" }, new[] { "prepare", "--game=a", "--game=b" },
                    new[] { "prepare", "--root=elsewhere" }, new[] { "prepare", "--tu=a\" --diagnostic" } })
                {
                    bool rejected = false;
                    try { Runtime.RecompStart(root, bad); } catch (ArgumentException) { rejected = true; }
                    Check(rejected, "invalid manager options");
                }
                var args = new[] { "prepare", "--game=" + data + "\\", "--tu=" + data + @"\update 6.zip",
                    "--dlc1=" + data + @"\free & all.rar", "--dlc2=" + data + @"\four=play" };
                Check(Runtime.RecompStart(root, new[] { "prepare", args[1], args[2], "--dlc1=", "--dlc2=" }).Arguments ==
                    Runtime.RecompStart(root, new[] { "prepare", args[1], args[2] }).Arguments, "empty optional manager fields");
                foreach (var command in new[] { args, new[] { "prepare", args[1], args[2] }, new[] { "prepare" }, new[] { "launch" } })
                {
                    var start = Runtime.RecompStart(root + "\\", command);
                    Check(start.FileName == Path.Combine(root, @"support\payload\python\python.exe") &&
                        !start.UseShellExecute && start.CreateNoWindow && start.EnvironmentVariables["RECOMPLAUNCHER_DATA"] == data,
                        "manager helper path and environment");
                    start.FileName = typeof(RuntimeTests).Assembly.Location;
                    var output = new StringWriter();
                    var errors = new StringWriter();
                    int code = Runtime.RunRecomp(start, output, errors);
                    Check(code == (command[0] == "launch" ? 43 : command.Length == 1 ? 0 : 7),
                        "manager child exit status");
                    Check(output.ToString().TrimEnd() == "progress 0.125 V\u00e9rification" + Environment.NewLine +
                        String.Join("|", command), "manager progress or input quoting");
                    Check(errors.ToString().TrimEnd() == (code == 7 ? "wrong-input game Pi\u00e8ce" : ""),
                        "manager failure forwarded exactly once");
                }
            }
            finally
            {
                Environment.SetEnvironmentVariable("RECOMPLAUNCHER", oldMode);
                Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", oldData);
            }
        }

        internal static void Run()
        {
            string root = Directory.GetCurrentDirectory();
            string dir = Path.Combine(root, @"out\build\release");
            int verified = 0;
            string error = Runtime.Verify(root, (name, state) => { if (state == "Verified") verified++; });
            Check(verified == 3, "installed TU6 and pack hashes");
            Check(Runtime.SupportsUpdate(dir) ? error == null : error != null && error.Contains("TU6 game build"),
                error ?? "missing build compatibility warning");
            string scratch = Path.GetDirectoryName(typeof(RuntimeTests).Assembly.Location);
            string temp = Path.Combine(scratch, "Crackdown-launcher-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(temp);
            try
            {
                string game = Path.Combine(temp, @"out\build\release");
                string assets = Path.Combine(temp, "assets");
                Check(Runtime.CheckPackages(temp) == null, "base launch requires optional packages");
                Check(Runtime.CheckCompatibility(game, false, true).Contains("requires Title Update 6"), "DLC without TU6");
                Check(Runtime.CheckCompatibility(game, true, false).Contains("TU6 game build"), "update with old host");
                string path = @"dlc-packages\4D5307DC\00000002\E4DDBC100F97B6954B84E82ED807E79B5A4314C04D";
                Stub(assets, path);
                string sample = Path.Combine(assets, path);
                Check(Runtime.CheckPackages(temp).Contains("Four-Play Pack"), "corrupt DLC accepted");
                Check(Runtime.PackageState(sample, 7, new string('0', 64)) == "Hash mismatch", "hash mismatch");
                Check(Runtime.Verify(temp).Contains("Crackdown.exe"), "missing host");
                foreach (var name in new[] { "Crackdown.exe", "Crackdown.dll", "avcodec-62.dll", "avutil-60.dll",
                    "swresample-6.dll", "dxcompiler.dll", "dxil.dll" }) Stub(game, name);
                Check(Runtime.Verify(temp).Contains("hdd7"), "missing profile");
                Check(!Runtime.SupportsUpdate(game), "base-only installation accepted for TU6");
                Stub(game, @"compiler\xex_recomp.exe");
                Stub(game, @"compiler\config\game.toml");
                Check(!Runtime.SupportsUpdate(game), "older compiler config accepted for TU6");
                File.Copy(Path.Combine(root, @"config\game.toml"), Path.Combine(game, @"compiler\config\game.toml"), true);
                Check(Runtime.SupportsUpdate(game), "TU6 compiler config rejected");
                File.Delete(Path.Combine(game, @"compiler\xex_recomp.exe"));
                Stub(game, "Crackdown.update.dll");
                Check(Runtime.SupportsUpdate(game), "prebuilt TU6 rejected");
                Check(Runtime.CheckCompatibility(game, true, false) == null, "TU6 without optional DLC rejected");
                Check(Runtime.CheckCompatibility(game, true, true) == null, "TU6 with DLC rejected");
                Stub(game, @"hdd7\profile.bin");
                Check(Runtime.Verify(temp).Contains("default.xex"), "missing disc");
                Stub(assets, "default.xex");
                Stub(assets, "global.dff");
                Check(Runtime.Verify(temp).Contains("fullcity.dff"), "missing city");
                foreach (var name in new[] { "fullcity.dff", "fullcity_0100_EnvironmentBlocks.dff",
                    @"Streaming\global.resblock", @"Streaming\fullcity.resblock",
                    @"Streaming\fullcity_0100_EnvironmentBlocks.resblock", @"XUIFrontEnd\scene.xzp",
                    @"crowd\crowdConcat.ccf" }) Stub(assets, name);
                Check(Runtime.Verify(temp).Contains("version"), "wrong XEX");
                Directory.CreateDirectory(Path.Combine(game, "assets"));
                Check(Runtime.Verify(temp).Contains("hides"), "shadowed assets");

                string portable = Path.Combine(temp, "Portable setup");
                game = Path.Combine(portable, "game");
                assets = Path.Combine(portable, "assets");
                foreach (var name in new[] { "Crackdown.exe", "avcodec-62.dll",
                    "avutil-60.dll", "swresample-6.dll", "dxcompiler.dll", "dxil.dll" }) Stub(game, name);
                Check(Runtime.Verify(portable).Contains("Prepare files"), "portable first launch requires a saved profile");
                var shortcut = Runtime.StartCommand(portable, false, true);
                Check(shortcut.FileName == Path.Combine(portable, "Crackdown Launcher.exe") &&
                    shortcut.WorkingDirectory == portable && !shortcut.UseShellExecute, "shortcut setup fallback");
                Stub(assets, ".crackdown-ready.json");
                Check(Runtime.Verify(portable).Contains("Prepare files"), "legacy marker skipped the required rebuild");
                Stub(assets, ".crackdown-ready-v3.json");
                Stub(portable, @"support\.prepare-required");
                Check(Runtime.Verify(portable).Contains("Prepare files"), "stale build after incremental update");
                File.Delete(Path.Combine(portable, @"support\.prepare-required"));
                Check(Runtime.Verify(portable).Contains("Crackdown.update.dll"), "missing compiled update");
                Stub(game, "Crackdown.update.dll");
                Check(Runtime.Verify(portable).Contains("Prepare files"), "disc missing after setup");
                Check(Runtime.CheckPackages(portable).Contains("Title Update 6"), "portable update requirement");
                Check(!Directory.Exists(Path.Combine(game, "hdd7")), "verification created a profile");
                Stub(game, "hdd7");
                Check(Runtime.Verify(portable).Contains("hdd7"), "file masquerading as portable profile");
                File.Delete(Path.Combine(game, "hdd7"));
                var play = Runtime.GameStart(portable, false);
                Check(play.WorkingDirectory == game && play.FileName == Path.Combine(game, "Crackdown.exe") &&
                    play.Arguments == "--instance 7" && play.EnvironmentVariables["XEX_LANE_VERTEX_REUSE"] == "0",
                    "portable profile 7 launch");
                Check(!play.EnvironmentVariables.ContainsKey("XEX_SKIP_INTRO") && Runtime.SkipIntroDefault(portable),
                    "no launcher override before first toggle");
                File.WriteAllText(Path.Combine(game, "settings.toml"), "# skip_intro = true\nskip_intro=false # keep\n");
                Check(!Runtime.SkipIntroDefault(portable), "use existing game preference");
                File.WriteAllText(Path.Combine(game, "settings.toml"), "[other]\nskip_intro=false\n");
                Check(Runtime.SkipIntroDefault(portable), "ignore nested settings");
                string prefs = Runtime.PreferencesPath(portable);
                Directory.CreateDirectory(Path.GetDirectoryName(prefs));
                File.WriteAllText(prefs, "skip_intro=0\n");
                Check(Runtime.GameStart(portable, false).EnvironmentVariables["XEX_SKIP_INTRO"] == "0" &&
                    Runtime.GameStart(portable, true, true).EnvironmentVariables["XEX_SKIP_INTRO"] == "1",
                    "shortcut honors saved intro preference and explicit UI choice takes priority");
                File.WriteAllText(prefs, "skip_intro=10\n");
                Check(Runtime.SkipIntroPreference(portable) == null, "reject invalid intro flag");
                var setup = Runtime.PrepareStart(portable);
                Check(setup.FileName == Path.Combine(portable, @"support\payload\python\python.exe") &&
                    setup.Arguments == @"-B support\payload\setup_backend.py prepare" && setup.WorkingDirectory == portable &&
                    setup.RedirectStandardOutput && setup.RedirectStandardError && !setup.UseShellExecute && setup.CreateNoWindow,
                    "portable setup command");
                Check(Runtime.PrepareStart(portable, true).Arguments == setup.Arguments + " --diagnostic", "opt-in setup logging");
                var scan = Runtime.ScanStart(portable);
                Check(Runtime.DlcStart(portable).Arguments == @"-B support\payload\setup_backend.py scan-dlc" &&
                    Runtime.DlcStart(portable, "dlc1").Arguments == @"-B support\payload\setup_backend.py install-dlc dlc1" &&
                    Runtime.DlcStart(portable, "dlc2", true).Arguments == @"-B support\payload\setup_backend.py verify-dlc dlc2" &&
                    Runtime.DlcStart(portable, "dlc2", false, portable + @"\test file.zip").Arguments.EndsWith(
                        " install-dlc dlc2 \"--file=" + portable + "\\test file.zip\""), "independent DLC helper commands");
                Check(scan.FileName == setup.FileName && scan.WorkingDirectory == portable &&
                    scan.Arguments == @"-B support\payload\setup_backend.py scan" && scan.CreateNoWindow,
                    "read-only portable input scan");
                scan.FileName = typeof(RuntimeTests).Assembly.Location;
                scan.Arguments = "--fixture-scan";
                string report = "";
                Runtime.RunHelper(scan, onAsset: line => report += line + ";").GetAwaiter().GetResult();
                Check(report == "asset update ready;asset dlc1 missing;asset dlc2 invalid;asset game multiple;asset build missing;",
                    "received all asset states in order");
                Check(Runtime.ProgressText("progress 0.75 Checking game files") == "75%  Checking game files" &&
                    Runtime.ProgressText("progress 1.5 over limit") == null && Runtime.ProgressText("messages") == null,
                    "setup progress");
                setup.FileName = typeof(RuntimeTests).Assembly.Location;
                setup.Arguments = "--fixture-prepare";
                string message = null;
                Runtime.RunHelper(setup, text => message = text).GetAwaiter().GetResult();
                Check(message == "75%  Checking game files", "redirected setup progress");
                setup.Arguments += " fail";
                string failure = null;
                try { Runtime.RunHelper(setup, text => { }).GetAwaiter().GetResult(); }
                catch (InvalidOperationException e) { failure = e.Message; }
                Check(failure == "Missing files", "setup failure detail");
                foreach (string action in new[] { "status", "install", "enable", "disable" })
                {
                    var command = Runtime.ModStart(portable, action);
                    Check(command.FileName == Path.Combine(portable, @"support\payload\python\python.exe") &&
                        command.WorkingDirectory == portable && command.Arguments == @"-B support\payload\mods.py " + action &&
                        !command.UseShellExecute && command.CreateNoWindow && command.RedirectStandardError &&
                        command.RedirectStandardOutput, "mod command " + action);
                }
                foreach (string action in new[] { null, "", "repair", "install --force" })
                {
                    bool rejected = false;
                    try { Runtime.ModStart(portable, action); }
                    catch (ArgumentException) { rejected = true; }
                    Check(rejected, "unknown mod action accepted");
                }
                var mod = Runtime.ModStart(portable, "install");
                mod.FileName = typeof(RuntimeTests).Assembly.Location;
                mod.Arguments = "--fixture-mod";
                message = null;
                Check(Runtime.RunHelper(mod, text => message = text).GetAwaiter().GetResult() == "enabled|Installed and enabled." &&
                    message == "50%  Downloading Judge Dredd", "mod progress and final status");
                mod.Arguments += " fail";
                failure = null;
                try { Runtime.RunHelper(mod, text => { }).GetAwaiter().GetResult(); }
                catch (InvalidOperationException e) { failure = e.Message; }
                Check(failure == "Download failed", "mod installation failure detail");
                var update = Runtime.UpdateStart(portable);
                Check(update.FileName == Path.Combine(portable, @"support\payload\python\python.exe") &&
                    update.Arguments == @"-B support\payload\check_updates.py" && update.WorkingDirectory == portable &&
                    update.RedirectStandardOutput && update.RedirectStandardError && !update.UseShellExecute && update.CreateNoWindow,
                    "portable release check command");
                update.FileName = typeof(RuntimeTests).Assembly.Location;
                update.Arguments = "--fixture-update";
                Check(Runtime.RunHelper(update, timeout: 10000).GetAwaiter().GetResult() == "Current release",
                    "release check result");
                update.Arguments += " fail";
                failure = null;
                try { Runtime.RunHelper(update, timeout: 10000).GetAwaiter().GetResult(); }
                catch (InvalidOperationException e) { failure = e.Message; }
                Check(failure == "Offline", "release check failure detail");
                update.Arguments = "--fixture-update sleep";
                bool timedOut = false;
                try { Runtime.RunHelper(update, timeout: 50).GetAwaiter().GetResult(); }
                catch (TimeoutException) { timedOut = true; }
                Check(timedOut, "release check timeout");
                Stub(assets, "SETUP.txt");
                Check(Runtime.InputDirectory(portable) == Path.Combine(temp, "assets"), "existing sibling installation");
                Stub(assets, "local.iso");
                Check(Runtime.InputDirectory(portable) == assets, "loose local files must take precedence");
                File.Delete(Path.Combine(assets, "local.iso"));
                Stub(assets, path);
                Stub(assets, UpdatePath);
                Stub(assets, "default.xex");
                Check(Runtime.InputDirectory(portable) == assets, "direct files must take precedence");
                string last = null;
                Runtime.CheckPackages(portable, (name, state) => { last = state; });
                Check(last == "Check size", "direct portable assets");
                Directory.CreateDirectory(Path.Combine(assets, ".installed"));
                Runtime.CheckPackages(portable, (name, state) => { last = state; });
                Check(last == "Not installed", "mixed direct and incomplete prepared assets");
                Stub(assets, @".installed\default.xex");
                Stub(assets, Path.Combine(".installed", path));
                Stub(assets, Path.Combine(".installed", UpdatePath));
                Runtime.CheckPackages(portable, (name, state) => { last = state; });
                Check(last == "Check size", "prepared portable assets");
                OptionalDlc(portable);
                Directory.CreateDirectory(Path.Combine(game, "assets"));
                Check(Runtime.Verify(portable).Contains("hides"), "portable shadowed assets");
                RecompFixture(portable, Path.Combine(temp, "Donn\u00e9es \u57ce\u5e02"));
            }
            finally
            {
                if (Path.GetFullPath(temp) == temp && Path.GetDirectoryName(temp) == scratch &&
                    Path.GetFileName(temp).StartsWith("Crackdown-launcher-", StringComparison.Ordinal))
                    Directory.Delete(temp, true);
            }

            var keys = new[] { "XEX_DIAGNOSTICS", "XEX_PERF", "XEX_HITCH_TRACE", "XEX_TITLE_STORAGE_CHECK", "XEX_SYSTEM_LINK_PEER", "XEX_TITLE_UPDATE",
                "XEX_SYSTEM_LINK_LOCAL", "XEX_PAD_SCRIPT", "REXLIVELESS_SERVER", "REXLIVELESS_MOCK",
                "REXLIVELESS_LOOPBACK_SLOT", "XEX_LANE_VERTEX_REUSE", "SDL_AUDIO_DRIVER", "SDL_AUDIODRIVER" };
            var previous = Array.ConvertAll(keys, key => Environment.GetEnvironmentVariable(key));
            try
            {
                foreach (var key in keys) Environment.SetEnvironmentVariable(key, key.StartsWith("SDL_") ? "DuMmY" : "1");
                Environment.SetEnvironmentVariable("XEX_HITCH_TRACE", "bogus");
                var start = Runtime.GameStart(root, false);
                Check(start.FileName == Path.Combine(dir, "Crackdown.exe") && start.WorkingDirectory == dir &&
                    start.Arguments == "--instance 7" && !start.UseShellExecute, "direct profile 7 launch");
                var env = start.EnvironmentVariables;
                foreach (var key in keys)
                    if (key != "XEX_LANE_VERTEX_REUSE" && key != "XEX_DIAGNOSTICS") Check(!env.ContainsKey(key), key);
                Check(env["XEX_LANE_VERTEX_REUSE"] == "0" && env["XEX_TILED_BATCH"] == "0" &&
                    env["XEX_STATIC_MESH"] == "1" && env["XEX_SMALL_CITY"] == "wide" && env["XEX_STATIC_SHADOW"] == "0" &&
                    env["XEX_FULL_SCREEN_WORLD"] == "1" && env["XEX_RENDER_COMBINED"] == "1" &&
                    env["XEX_WORLD_RESOLVE_PAIR"] == "1" && env["XEX_FULL_HEIGHT_WORLD"] == "1" &&
                    env["XEX_BATCH_VERTEX_COPIES"] == "ahead", "renderer");
                var diag = Runtime.GameStart(root, true).EnvironmentVariables;
                Check(env["XEX_DIAGNOSTICS"] == "0" && diag["XEX_DIAGNOSTICS"] == "1" &&
                    diag["XEX_HITCH_TRACE"] == "1" && !diag.ContainsKey("XEX_PERF") &&
                    diag.Count == env.Count + 1, "one-run diagnostics");
                foreach (string key in env.Keys) if (key != "XEX_DIAGNOSTICS") Check(diag[key] == env[key], "unexpected diagnostic change");
                var next = Runtime.GameStart(root, false).EnvironmentVariables;
                Check(next["XEX_DIAGNOSTICS"] == "0" && !next.ContainsKey("XEX_HITCH_TRACE") &&
                    !next.ContainsKey("XEX_PERF"), "diagnostics persisted");
                Check(Environment.GetEnvironmentVariable("XEX_HITCH_TRACE") == "bogus" &&
                    Environment.GetEnvironmentVariable("XEX_PERF") == "1", "parent diagnostics changed");
                foreach (string key in new[] { "SDL_AUDIO_DRIVER", "SDL_AUDIODRIVER" })
                {
                    Check(Environment.GetEnvironmentVariable(key) == "DuMmY", "parent audio driver changed");
                    Environment.SetEnvironmentVariable(key, "wasapi");
                    Check(Runtime.GameStart(root, false).EnvironmentVariables[key] == "wasapi", "audio driver removed");
                }
                Check(Environment.GetEnvironmentVariable("XEX_LANE_VERTEX_REUSE") == "1", "parent environment changed");
            }
            finally
            {
                for (int i = 0; i < keys.Length; ++i) Environment.SetEnvironmentVariable(keys[i], previous[i]);
            }
            Console.WriteLine("PASS automatic TU6 and both pack hashes, base only, optional DLC, incompatible host guard, corrupt files, profile 7 child settings and diagnostics. No game started.");
        }
    }
}
