using System.Drawing.Drawing2D;

namespace DeskBuddy.Companion;

/// <summary>The Desk Buddy logo: a small screen on a desk, embedded from assets/desk-buddy.ico.</summary>
static class Brand
{
    static Icon Load(int size)
    {
        using var s = typeof(Brand).Assembly.GetManifestResourceStream("DeskBuddy.ico")
            ?? throw new InvalidOperationException("The logo resource is missing.");
        return new Icon(s, size, size);
    }

    /// <summary>The logo for window title bars and the taskbar.</summary>
    public static Icon AppIcon { get; } = Load(256);

    /// <summary>The logo at tray size with a status dot in its corner.</summary>
    public static Icon TrayIcon(Color dot)
    {
        using var bmp = new Bitmap(32, 32);
        using (var g = Graphics.FromImage(bmp))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            using (var logo = Load(32)) g.DrawIcon(logo, new Rectangle(0, 0, 32, 32));
            using var ring = new SolidBrush(Color.FromArgb(0x1F, 0x3A, 0x5F));
            g.FillEllipse(ring, 18, 18, 14, 14);
            using var b = new SolidBrush(dot);
            g.FillEllipse(b, 20, 20, 10, 10);
        }
        var h = bmp.GetHicon();
        try { return (Icon)Icon.FromHandle(h).Clone(); }
        finally { DestroyIcon(h); }
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool DestroyIcon(IntPtr hIcon);
}
