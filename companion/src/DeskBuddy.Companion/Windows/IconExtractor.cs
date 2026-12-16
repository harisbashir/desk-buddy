using System.Collections.Concurrent;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using DeskBuddy.Core;
using DeskBuddy.Protocol;
using Microsoft.Win32;

namespace DeskBuddy.Companion.Windows;

/// <summary>
/// Finds a 48×48 icon for a launcher entry: the entry's own IconPath, else the site's favicon for web
/// links, else the icon of the exe (or of the program registered for the URI scheme).
/// </summary>
public sealed class IconExtractor
{
    const int Side = Frames.IconSize;
    static readonly HttpClient Http = new() { Timeout = TimeSpan.FromSeconds(4) };
    readonly ConcurrentDictionary<string, byte[]?> _cache = new();

    public byte[]? Rgba48(AppEntry app) =>
        _cache.GetOrAdd($"{app.IconPath}|{app.Target}", _ => Find(app));

    static byte[]? Find(AppEntry app)
    {
        if (!string.IsNullOrWhiteSpace(app.IconPath) && FromFile(app.IconPath) is { } custom) return custom;
        if (ProcessLauncher.IsUri(app.Target, out var scheme))
        {
            if (ProcessLauncher.IsWeb(scheme))
                return Favicon(app.Target) ?? FromExe(HandlerExe(BrowserProgId(scheme)));
            return FromExe(HandlerExe(scheme));
        }
        return FromExe(app.Target);
    }

    /// <summary>The site's own /favicon.ico; asks only the site the link points to.</summary>
    static byte[]? Favicon(string url)
    {
        try
        {
            var uri = new Uri(new Uri(url), "/favicon.ico");
            var bytes = Http.GetByteArrayAsync(uri).GetAwaiter().GetResult();
            using var ms = new MemoryStream(bytes);
            return FromStream(ms);
        }
        catch (Exception) { return null; }
    }

    static byte[]? FromFile(string path)
    {
        try
        {
            if (!File.Exists(path)) return null;
            var ext = Path.GetExtension(path).ToLowerInvariant();
            if (ext is ".exe" or ".dll" or ".lnk") return FromExe(path);
            using var fs = File.OpenRead(path);
            return FromStream(fs);
        }
        catch (Exception) { return null; }
    }

    static byte[]? FromStream(Stream s)
    {
        // .ico: let Icon pick the frame nearest 48 px; anything else goes through Image.
        var head = new byte[4];
        s.ReadExactly(head);
        s.Position = 0;
        if (head is [0, 0, 1, 0])
        {
            using var icon = new Icon(s, Side, Side);
            using var bmp = icon.ToBitmap();
            return Render(bmp);
        }
        using var img = Image.FromStream(s);
        return Render(img);
    }

    static byte[]? FromExe(string? path)
    {
        if (string.IsNullOrWhiteSpace(path)) return null;
        try
        {
            if (!Path.IsPathRooted(path)) path = Resolve(path);
            if (path is null || !File.Exists(path)) return null;
            using var icon = Icon.ExtractAssociatedIcon(path);
            if (icon is null) return null;
            using var sized = new Icon(icon, Side, Side);
            using var bmp = sized.ToBitmap();
            return Render(bmp);
        }
        catch (Exception) { return null; }  // e.g. WindowsApps folders deny access
    }

    /// <summary>"explorer.exe" → full path via the Windows folder and PATH.</summary>
    static string? Resolve(string name)
    {
        var dirs = new[] { Environment.GetFolderPath(Environment.SpecialFolder.Windows), Environment.SystemDirectory }
            .Concat((Environment.GetEnvironmentVariable("PATH") ?? "").Split(';', StringSplitOptions.RemoveEmptyEntries));
        foreach (var d in dirs)
        {
            var p = Path.Combine(d, name);
            if (File.Exists(p)) return p;
        }
        return null;
    }

    static string BrowserProgId(string scheme) =>
        Registry.CurrentUser.OpenSubKey($@"Software\Microsoft\Windows\Shell\Associations\UrlAssociations\{scheme}\UserChoice")
            ?.GetValue("ProgId") as string ?? scheme;

    /// <summary>The exe in HKCR\&lt;key&gt;\shell\open\command, e.g. "C:\…\Spotify.exe" --uri=%1 → C:\…\Spotify.exe.</summary>
    static string? HandlerExe(string key)
    {
        var cmd = Registry.ClassesRoot.OpenSubKey($@"{key}\shell\open\command")?.GetValue(null) as string;
        if (string.IsNullOrWhiteSpace(cmd)) return null;
        cmd = cmd.Trim();
        if (cmd.StartsWith('"'))
        {
            var end = cmd.IndexOf('"', 1);
            return end > 1 ? cmd[1..end] : null;
        }
        var exe = cmd.IndexOf(".exe", StringComparison.OrdinalIgnoreCase);
        return exe > 0 ? cmd[..(exe + 4)] : cmd.Split(' ')[0];
    }

    /// <summary>Draws the image into 48×48 (aspect kept, centred) and returns RGBA bytes.</summary>
    static byte[] Render(Image img)
    {
        using var bmp = new Bitmap(Side, Side, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(bmp))
        {
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.Clear(Color.Transparent);
            float scale = Math.Min((float)Side / img.Width, (float)Side / img.Height);
            float w = img.Width * scale, h = img.Height * scale;
            g.DrawImage(img, (Side - w) / 2, (Side - h) / 2, w, h);
        }
        var data = bmp.LockBits(new Rectangle(0, 0, Side, Side), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        try
        {
            var bgra = new byte[Side * Side * 4];
            for (int y = 0; y < Side; y++)
                System.Runtime.InteropServices.Marshal.Copy(data.Scan0 + y * data.Stride, bgra, y * Side * 4, Side * 4);
            for (int i = 0; i < bgra.Length; i += 4) (bgra[i], bgra[i + 2]) = (bgra[i + 2], bgra[i]);  // BGRA → RGBA
            return bgra;
        }
        finally { bmp.UnlockBits(data); }
    }
}
