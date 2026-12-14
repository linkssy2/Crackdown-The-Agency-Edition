using System;
using System.Windows;

namespace PacificCity
{
    internal static class PlayShortcut
    {
        [STAThread]
        static int Main()
        {
            try
            {
                using (var process = Runtime.Play(AppDomain.CurrentDomain.BaseDirectory, false, true))
                {
                    if (process == null) throw new InvalidOperationException("Windows could not start Crackdown.");
                    process.WaitForExit();
                    return process.ExitCode;
                }
            }
            catch (Exception error)
            {
                MessageBox.Show(error.Message, "Play Crackdown", MessageBoxButton.OK, MessageBoxImage.Warning);
                return 1;
            }
        }
    }
}
