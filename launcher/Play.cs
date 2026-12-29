using System;
using System.IO;
using System.Text;
using System.Windows;

namespace PacificCity
{
    internal static class PlayShortcut
    {
        [STAThread]
        static int Main(string[] args)
        {
            try
            {
                string root = AppDomain.CurrentDomain.BaseDirectory;
                if (args.Length != 0)
                {
                    // WinExe can inherit redirected handles without a console code page.
                    var utf8 = new UTF8Encoding(false);
                    Console.SetError(new StreamWriter(Console.OpenStandardError(), utf8) { AutoFlush = true });
                    Console.SetOut(new StreamWriter(Console.OpenStandardOutput(), utf8) { AutoFlush = true });
                    return Runtime.RunRecomp(Runtime.RecompStart(root, args), Console.Out, Console.Error);
                }
                using (var process = Runtime.Play(root, false, true))
                {
                    if (process == null) throw new InvalidOperationException("Windows could not start Crackdown.");
                    process.WaitForExit();
                    return process.ExitCode;
                }
            }
            catch (Exception error)
            {
                if (args.Length != 0) Console.Error.WriteLine(error.GetBaseException().Message);
                else MessageBox.Show(error.Message, "Play Crackdown", MessageBoxButton.OK, MessageBoxImage.Warning);
                return 1;
            }
        }
    }
}
