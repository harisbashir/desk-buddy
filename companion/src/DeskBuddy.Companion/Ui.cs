namespace DeskBuddy.Companion;

/// <summary>Small builders so the windows lay out by flow (DPI-safe) instead of fixed pixel positions.</summary>
static class Ui
{
    public static FlowLayoutPanel Stack(params Control[] children)
    {
        var p = new FlowLayoutPanel
        {
            FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(12), Dock = DockStyle.Fill, AutoScroll = true,
        };
        p.Controls.AddRange(children);
        return p;
    }

    public static FlowLayoutPanel Row(params Control[] children)
    {
        var p = new FlowLayoutPanel
        {
            FlowDirection = FlowDirection.LeftToRight, WrapContents = false, AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink, Margin = new Padding(0, 2, 0, 2),
        };
        p.Controls.AddRange(children);
        return p;
    }

    public static Label Heading(string text) => new()
    {
        Text = text, AutoSize = true, Font = new Font(SystemFonts.MessageBoxFont!.FontFamily, 10.5f, FontStyle.Bold),
        Margin = new Padding(0, 10, 0, 4),
    };

    public static Label Text(string text) => new() { Text = text, AutoSize = true, Margin = new Padding(0, 6, 6, 2) };

    /// <summary>Secondary explanatory text under a field.</summary>
    public static Label Hint(string text, int width = 440) => new()
    {
        Text = text, AutoSize = true, MaximumSize = new Size(width, 0), Tag = "secondary",
        ForeColor = Theme.SecondaryText, Margin = new Padding(0, 0, 0, 6),
    };

    /// <summary>A line that reports success or failure in words, colour only as a second cue.</summary>
    public static Label Status() => new() { AutoSize = true, MaximumSize = new Size(440, 0), Tag = "status", Margin = new Padding(0, 4, 0, 4) };

    public static void Report(Label l, bool ok, string message)
    {
        l.Text = message;
        l.ForeColor = ok ? Theme.SuccessText : Theme.ErrorText;
    }

    public static Button Button(string text, EventHandler? click = null)
    {
        var b = new Button { Text = text, AutoSize = true, MinimumSize = new Size(88, 28), Margin = new Padding(0, 2, 8, 2) };
        if (click is not null) b.Click += click;
        return b;
    }

    public static TextBox Field(int width = 300, string? placeholder = null) =>
        new() { Width = width, PlaceholderText = placeholder ?? "", Margin = new Padding(0, 2, 6, 2) };

    public static void SetupDialog(Form f, string title)
    {
        f.Text = title;
        f.FormBorderStyle = FormBorderStyle.FixedDialog;
        f.MaximizeBox = f.MinimizeBox = false;
        f.ShowInTaskbar = false;
        f.StartPosition = FormStartPosition.CenterParent;
        f.AutoScaleMode = AutoScaleMode.Dpi;
        f.AutoSize = true;
        f.AutoSizeMode = AutoSizeMode.GrowAndShrink;
        f.Font = SystemFonts.MessageBoxFont;
        Theme.Attach(f);
    }
}
