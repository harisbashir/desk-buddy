using System.ComponentModel;
using System.Diagnostics;
using DeskBuddy.Core;
using Microsoft.Win32;

namespace DeskBuddy.Companion.Windows;

/// <summary>Opens launcher entries the way Explorer would (exe paths, URIs, documents).</summary>
public sealed class ProcessLauncher : ILauncher
{
    readonly IconExtractor _icons = new();

    public LaunchResult Launch(AppEntry app)
    {
        if (IsUri(app.Target, out var scheme))
        {
            if (!IsWeb(scheme) && Registry.ClassesRoot.OpenSubKey(scheme) is null) return LaunchResult.NotFound;
        }
        else if (Path.IsPathRooted(app.Target) && !File.Exists(app.Target) && !Directory.Exists(app.Target))
        {
            return LaunchResult.NotFound;
        }
        // Desk Buddy runs as admin for the sensors; what it opens shouldn't.
        if (Elevation.ShellExecuteAsUser(app.Target, app.Args ?? "") == true) return LaunchResult.Ok;
        try
        {
            using var p = Process.Start(new ProcessStartInfo(app.Target)
            {
                UseShellExecute = true,
                Arguments = app.Args ?? "",
            });
            return LaunchResult.Ok;
        }
        catch (Win32Exception e) when (e.NativeErrorCode is 2 or 3)  // file / path not found
        {
            return LaunchResult.NotFound;
        }
        catch (Exception)
        {
            return LaunchResult.Failed;
        }
    }

    public byte[]? IconRgba48(AppEntry app) => _icons.Rgba48(app);

    /// <summary>"spotify:", "https://…" are URIs; "C:\…" (a drive letter) is not.</summary>
    internal static bool IsUri(string target, out string scheme)
    {
        scheme = "";
        var i = target.IndexOf(':');
        if (i < 2) return false;
        scheme = target[..i].ToLowerInvariant();
        return scheme.All(c => char.IsAsciiLetterOrDigit(c) || c is '+' or '-' or '.');
    }

    internal static bool IsWeb(string scheme) => scheme is "http" or "https";
}
