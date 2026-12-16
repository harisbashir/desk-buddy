using System.Diagnostics;
using Microsoft.Win32;

namespace DeskBuddy.Companion;

/// <summary>Copies DeskBuddy.exe to %LOCALAPPDATA%\DeskBuddy and starts it with Windows. No admin rights needed.</summary>
static class Install
{
    const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    const string RunValue = "DeskBuddy";

    public static string DataDir { get; } =
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "DeskBuddy");
    public static string InstalledExe => Path.Combine(DataDir, "DeskBuddy.exe");

    static string CurrentExe => Environment.ProcessPath ?? Application.ExecutablePath;

    public static bool IsInstalledCopy =>
        string.Equals(Path.GetFullPath(CurrentExe), Path.GetFullPath(InstalledExe), StringComparison.OrdinalIgnoreCase);

    /// <summary>
    /// True when this process should keep running. When started from elsewhere (e.g. Downloads), copies itself
    /// into place, starts the installed copy and returns false.
    /// </summary>
    public static bool EnsureInstalled(Func<bool> otherInstanceRunning)
    {
        if (IsInstalledCopy)
        {
            SetRunAtStartup();
            return true;
        }
        if (otherInstanceRunning())
        {
            MessageBox.Show("Desk Buddy is already running. Quit it from the tray icon first, then open this file again to update.",
                "Desk Buddy", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return false;
        }
        try
        {
            Directory.CreateDirectory(DataDir);
            File.Copy(CurrentExe, InstalledExe, overwrite: true);
            SetRunAtStartup();
            Process.Start(new ProcessStartInfo(InstalledExe) { UseShellExecute = true, Arguments = "--installed" });
        }
        catch (Exception e)
        {
            MessageBox.Show($"Desk Buddy couldn't install itself to {DataDir}.\n\n{e.Message}", "Desk Buddy",
                MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        return false;
    }

    static void SetRunAtStartup()
    {
        try
        {
            using var key = Registry.CurrentUser.CreateSubKey(RunKey);
            key.SetValue(RunValue, $"\"{InstalledExe}\"");
        }
        catch (Exception) { /* policy may block it; the app still works when started by hand */ }
    }
}
