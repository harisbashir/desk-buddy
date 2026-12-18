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
            AddStartMenuShortcut();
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
            AddStartMenuShortcut();
            Process.Start(new ProcessStartInfo(InstalledExe) { UseShellExecute = true, Arguments = "--installed" });
        }
        catch (Exception e)
        {
            MessageBox.Show($"Desk Buddy couldn't install itself to {DataDir}.\n\n{e.Message}", "Desk Buddy",
                MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        return false;
    }

    static string NewExe => Path.Combine(DataDir, "DeskBuddy.new.exe");
    static string OldExe => Path.Combine(DataDir, "DeskBuddy.old.exe");

    /// <summary>
    /// Called at start by the installed copy: removes the previous version and, when an update is waiting
    /// (a swap that failed last time), puts it in place and starts it. False when this process should exit.
    /// </summary>
    public static bool ApplyPendingUpdate()
    {
        if (!IsInstalledCopy) return true;
        try { if (File.Exists(OldExe)) File.Delete(OldExe); } catch (Exception) { /* still running; next start */ }
        if (!File.Exists(NewExe)) return true;
        return !TrySwapAndRestart();
    }

    /// <summary>Writes the downloaded exe next to the installed one and swaps it in. True when the new version is starting.</summary>
    public static bool StageUpdate(byte[] exe)
    {
        Directory.CreateDirectory(DataDir);
        File.WriteAllBytes(NewExe, exe);
        return TrySwapAndRestart();
    }

    /// <summary>Starts the installed copy again (it takes over once this process quits). False when not installed.</summary>
    public static bool Restart()
    {
        if (!IsInstalledCopy) return false;
        try { Process.Start(new ProcessStartInfo(InstalledExe) { UseShellExecute = true, Arguments = "--installed --restarting" })?.Dispose(); }
        catch (Exception) { return false; }
        return true;
    }

    static bool TrySwapAndRestart()
    {
        try
        {
            // Windows lets a running exe be renamed, not overwritten.
            if (File.Exists(OldExe)) File.Delete(OldExe);
            if (File.Exists(InstalledExe)) File.Move(InstalledExe, OldExe);
            File.Move(NewExe, InstalledExe);
            Process.Start(new ProcessStartInfo(InstalledExe) { UseShellExecute = true, Arguments = "--installed --restarting" });
            return true;
        }
        catch (Exception)
        {
            if (!File.Exists(InstalledExe) && File.Exists(OldExe)) File.Move(OldExe, InstalledExe);  // keep a working copy
            return false;
        }
    }

    static string ShortcutPath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Desk Buddy.lnk");

    /// <summary>A Start menu entry, so Desk Buddy can be found and opened again after quitting it.</summary>
    static void AddStartMenuShortcut()
    {
        try
        {
            if (Type.GetTypeFromProgID("WScript.Shell") is not { } t) return;
            dynamic shell = Activator.CreateInstance(t)!;
            try
            {
                dynamic link = shell.CreateShortcut(ShortcutPath);
                link.TargetPath = InstalledExe;
                link.WorkingDirectory = DataDir;
                link.IconLocation = InstalledExe + ",0";
                link.Description = "Desk Buddy: PC stats, music and app buttons on your desk display";
                link.Save();
            }
            finally { System.Runtime.InteropServices.Marshal.FinalReleaseComObject(shell); }
        }
        catch (Exception) { /* no shortcut: the app still starts with Windows */ }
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
