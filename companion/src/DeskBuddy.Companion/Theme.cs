using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace DeskBuddy.Companion;

/// <summary>Follows the Windows app theme (Settings › Personalization › Colors) for the app's windows.</summary>
static class Theme
{
    public static bool IsDark
    {
        get
        {
            try
            {
                using var k = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");
                return k?.GetValue("AppsUseLightTheme") is int v && v == 0;
            }
            catch (Exception) { return false; }
        }
    }

    // Dark palette close to Windows 11's own dark controls. Light mode keeps the system colors untouched.
    static readonly Color DarkBack = Color.FromArgb(0x20, 0x20, 0x20);
    static readonly Color DarkSurface = Color.FromArgb(0x2B, 0x2B, 0x2B);
    static readonly Color DarkText = Color.FromArgb(0xF3, 0xF3, 0xF3);
    static readonly Color DarkBorder = Color.FromArgb(0x55, 0x55, 0x55);
    public static Color SecondaryText => IsDark ? Color.FromArgb(0xC8, 0xC8, 0xC8) : SystemColors.GrayText;
    public static Color ErrorText => IsDark ? Color.FromArgb(0xFF, 0x99, 0xA4) : Color.FromArgb(0xC4, 0x2B, 0x1C);
    public static Color SuccessText => IsDark ? Color.FromArgb(0x6C, 0xCB, 0x5F) : Color.FromArgb(0x0F, 0x7B, 0x0F);

    /// <summary>Applies the current theme to a form and re-applies when Windows switches.</summary>
    public static void Attach(Form form)
    {
        void Apply() { ApplyTo(form); }
        UserPreferenceChangedEventHandler h = (_, e) =>
        {
            if (e.Category == UserPreferenceCategory.General && form.IsHandleCreated) form.BeginInvoke(Apply);
        };
        SystemEvents.UserPreferenceChanged += h;
        form.FormClosed += (_, _) => SystemEvents.UserPreferenceChanged -= h;
        form.HandleCreated += (_, _) => Apply();
        if (form.IsHandleCreated) Apply();
    }

    static void ApplyTo(Form form)
    {
        bool dark = IsDark;
        int on = dark ? 1 : 0;
        _ = DwmSetWindowAttribute(form.Handle, 20, ref on, sizeof(int));  // DWMWA_USE_IMMERSIVE_DARK_MODE
        Paint(form, dark);
        form.Invalidate(true);
    }

    static void Paint(Control c, bool dark)
    {
        switch (c)
        {
            case TextBox or ComboBox or ListView or NumericUpDown or ListBox:
                c.BackColor = dark ? DarkSurface : SystemColors.Window;
                c.ForeColor = dark ? DarkText : SystemColors.WindowText;
                break;
            case Button b:
                b.FlatStyle = dark ? FlatStyle.Flat : FlatStyle.Standard;
                b.FlatAppearance.BorderColor = DarkBorder;
                b.BackColor = dark ? DarkSurface : SystemColors.Control;
                b.ForeColor = dark ? DarkText : SystemColors.ControlText;
                b.UseVisualStyleBackColor = !dark;
                break;
            case TabPage or Form or Panel or GroupBox or TabControl or TrackBar or CheckBox or Label:
                c.BackColor = dark ? DarkBack : SystemColors.Control;
                if (c.Tag as string is not ("secondary" or "status")) c.ForeColor = dark ? DarkText : SystemColors.ControlText;
                else if (c.Tag as string == "secondary") c.ForeColor = SecondaryText;
                break;
        }
        if (c is TabPage tp) tp.UseVisualStyleBackColor = !dark;
        foreach (Control child in c.Controls) Paint(child, dark);
    }

    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int value, int size);
}
