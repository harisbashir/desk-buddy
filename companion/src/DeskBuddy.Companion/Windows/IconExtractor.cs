using System.Collections.Concurrent;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
using DeskBuddy.Core;
using DeskBuddy.Protocol;
using Microsoft.Win32;

namespace DeskBuddy.Companion.Windows;

/// <summary>
/// Finds a 48×48 icon for a launcher entry: the entry's own IconPath, else the site's favicon for web
/// links, else the icon of the exe (or of the program registered for the URI scheme). Store (MSIX) apps
/// such as Spotify and WhatsApp register their schemes through an app ID rather than an exe, and their
/// exes sit in the locked WindowsApps folder, so those icons come from the shell instead.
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
            return FromExe(HandlerExe(scheme)) ?? FromExe(AssocQuery(scheme, AssocStrExecutable))
                ?? ShellIcon(AssocQuery(scheme, AssocStrAppId) is { } aumid ? @"shell:AppsFolder\" + aumid : null);
        }
        return FromExe(app.Target) ?? ShellIcon(Path.IsPathRooted(app.Target) ? app.Target : null);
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

    const int AssocfIsProtocol = 0x1000, AssocStrExecutable = 2, AssocStrAppId = 21;

    [DllImport("shlwapi.dll", CharSet = CharSet.Unicode)]
    static extern int AssocQueryString(int flags, int str, string assoc, string? extra, StringBuilder? output, ref uint length);

    /// <summary>What Windows itself would use for the scheme: the handler's exe, or a Store app's AppUserModelID.</summary>
    static string? AssocQuery(string scheme, int what)
    {
        try
        {
            uint len = 1024;
            var sb = new StringBuilder((int)len);
            if (AssocQueryString(AssocfIsProtocol, what, scheme, null, sb, ref len) != 0) return null;
            var s = sb.ToString();
            return string.IsNullOrWhiteSpace(s) ? null : s;
        }
        catch (Exception) { return null; }
    }

    [ComImport, Guid("bcc18b79-ba16-442f-80c4-8a59c30c463b"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IShellItemImageFactory
    {
        [PreserveSig] int GetImage(NativeSize size, int flags, out IntPtr bitmap);
    }

    [StructLayout(LayoutKind.Sequential)]
    struct NativeSize { public int Cx, Cy; }

    [DllImport("shell32.dll", CharSet = CharSet.Unicode, PreserveSig = false)]
    static extern void SHCreateItemFromParsingName(string path, IntPtr bindCtx, [In] ref Guid riid,
        [MarshalAs(UnmanagedType.Interface)] out IShellItemImageFactory item);

    [StructLayout(LayoutKind.Sequential)]
    struct BitmapInfoHeader
    {
        public int Size, Width, Height;
        public short Planes, BitCount;
        public int Compression, SizeImage, XPelsPerMeter, YPelsPerMeter, ClrUsed, ClrImportant;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct NativeBitmap { public int Type, Width, Height, WidthBytes; public short Planes, BitsPixel; public IntPtr Bits; }

    [DllImport("gdi32.dll")] static extern int GetObject(IntPtr h, int size, out NativeBitmap bm);
    [DllImport("gdi32.dll")] static extern int GetDIBits(IntPtr dc, IntPtr bmp, uint start, uint lines, byte[] bits, ref BitmapInfoHeader info, uint usage);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr h);
    [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr hwnd);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr hwnd, IntPtr dc);

    /// <summary>The icon Explorer shows for a parsing name (a file path or shell:AppsFolder\&lt;AUMID&gt;), alpha kept.</summary>
    static byte[]? ShellIcon(string? parsingName)
    {
        if (string.IsNullOrWhiteSpace(parsingName)) return null;
        IntPtr hbmp = IntPtr.Zero;
        try
        {
            var iid = typeof(IShellItemImageFactory).GUID;
            SHCreateItemFromParsingName(parsingName, IntPtr.Zero, ref iid, out var factory);
            const int IconOnly = 0x4;
            if (factory.GetImage(new NativeSize { Cx = Side, Cy = Side }, IconOnly, out hbmp) != 0 || hbmp == IntPtr.Zero)
                return null;
            if (GetObject(hbmp, Marshal.SizeOf<NativeBitmap>(), out var bm) == 0 || bm.Width <= 0 || bm.Height <= 0) return null;
            var info = new BitmapInfoHeader
            {
                Size = Marshal.SizeOf<BitmapInfoHeader>(), Width = bm.Width, Height = -bm.Height,  // top-down
                Planes = 1, BitCount = 32,
            };
            var bits = new byte[bm.Width * bm.Height * 4];
            var dc = GetDC(IntPtr.Zero);
            try
            {
                if (GetDIBits(dc, hbmp, 0, (uint)bm.Height, bits, ref info, 0) == 0) return null;
            }
            finally { ReleaseDC(IntPtr.Zero, dc); }
            // Shell bitmaps carry premultiplied alpha; an all-zero alpha channel means the image is opaque.
            bool hasAlpha = false;
            for (int i = 3; i < bits.Length; i += 4) if (bits[i] != 0) { hasAlpha = true; break; }
            if (!hasAlpha) for (int i = 3; i < bits.Length; i += 4) bits[i] = 255;
            var handle = GCHandle.Alloc(bits, GCHandleType.Pinned);
            try
            {
                using var img = new Bitmap(bm.Width, bm.Height, bm.Width * 4, PixelFormat.Format32bppPArgb, handle.AddrOfPinnedObject());
                return Render(img);
            }
            finally { handle.Free(); }
        }
        catch (Exception) { return null; }
        finally { if (hbmp != IntPtr.Zero) DeleteObject(hbmp); }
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
