using System.Diagnostics;
using System.Security.Cryptography;
using Microsoft.Win32;

namespace DeskBuddy.Companion.Windows;

/// <summary>
/// PawnIO, the free signed driver LibreHardwareMonitor reads CPU temperature and motherboard fans through.
/// Desk Buddy downloads its official installer from GitHub, checks it against a pinned hash and runs it.
/// </summary>
static class PawnIoSetup
{
    const string Url = "https://github.com/namazso/PawnIO.Setup/releases/download/2.2.0/PawnIO_setup.exe";
    const string Sha256 = "1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032";
    static readonly Version MinVersion = new(2, 0);

    /// <summary>True when PawnIO 2 or later is installed. Read fresh each time, so it notices a new install.</summary>
    public static bool Installed
    {
        get
        {
            try
            {
                using var hklm = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64);
                using var key = hklm.OpenSubKey(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO");
                return Version.TryParse(key?.GetValue("DisplayVersion") as string, out var v) && v >= MinVersion;
            }
            catch (Exception) { return false; }
        }
    }

    /// <summary>Downloads and runs the installer (needs admin rights). Null on success, else what went wrong.</summary>
    public static async Task<string?> InstallAsync(HttpClient http)
    {
        if (!Elevation.IsElevated) return "Installing PawnIO needs admin rights. Restart Desk Buddy and choose Yes when Windows asks.";
        byte[] exe;
        try { exe = await http.GetByteArrayAsync(Url).ConfigureAwait(false); }
        catch (Exception) { return "Couldn't download PawnIO. Check your internet connection and try again."; }
        if (!Convert.ToHexString(SHA256.HashData(exe)).Equals(Sha256, StringComparison.OrdinalIgnoreCase))
            return "The PawnIO download didn't match the expected file, so it wasn't run.";

        var path = Path.Combine(Path.GetTempPath(), $"PawnIO_setup_{Guid.NewGuid():N}.exe");
        try
        {
            await File.WriteAllBytesAsync(path, exe).ConfigureAwait(false);
            using var p = Process.Start(new ProcessStartInfo(path, "-install") { UseShellExecute = false });
            if (p is not null) await p.WaitForExitAsync().ConfigureAwait(false);
        }
        catch (Exception) { return "PawnIO's installer couldn't be started."; }
        finally { try { File.Delete(path); } catch (Exception) { } }
        return Installed ? null : "PawnIO wasn't installed.";
    }
}
