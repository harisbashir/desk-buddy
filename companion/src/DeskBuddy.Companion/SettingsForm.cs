using DeskBuddy.Core;
using DeskBuddy.Core.Bambu;

namespace DeskBuddy.Companion;

/// <summary>Desk Buddy settings: Board, Apps, Printers, Display. OK/Apply save and push to the board.</summary>
sealed class SettingsForm : Form
{
    static readonly (string Label, ushort Seconds)[] DimChoices =
        [("Never", 0), ("After 1 minute", 60), ("After 2 minutes", 120), ("After 5 minutes", 300),
         ("After 10 minutes", 600), ("After 30 minutes", 1800)];

    readonly TrayApp _app;
    readonly Config _config;

    // Board
    readonly Label _boardStatus = Ui.Text("");
    readonly Label _firmware = Ui.Text("");
    readonly TextBox _address = Ui.Field(220, "Automatic");
    // Apps
    readonly ListView _apps = new() { View = View.Details, FullRowSelect = true, HideSelection = false, MultiSelect = false, Width = 440, Height = 170, HeaderStyle = ColumnHeaderStyle.Nonclickable };
    readonly List<AppEntry> _appList;
    readonly Button _addApp, _editApp, _removeApp, _upApp, _downApp;
    // Printers
    readonly TextBox _moonUrl = Ui.Field(300, "http://192.168.1.50:7125");
    readonly TextBox _moonKey = Ui.Field(300, "Only if Moonraker requires one");
    readonly Label _moonStatus = Ui.Status();
    readonly Label _bambuStatus = Ui.Text("");
    readonly ComboBox _region = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 140 };
    readonly ComboBox _printer = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 300 };
    readonly Button _signIn;
    readonly Label _bambuNote = Ui.Status();
    // Display
    readonly TrackBar _brightness = new() { Minimum = 10, Maximum = 255, TickFrequency = 25, Width = 300 };
    readonly Label _brightnessValue = Ui.Text("");
    readonly ComboBox _dim = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200 };

    public SettingsForm(TrayApp app)
    {
        _app = app;
        _config = app.Config;
        _appList = _config.Apps.Take(Config.MaxApps).ToList();

        Text = "Desk Buddy Settings";
        Font = SystemFonts.MessageBoxFont;
        AutoScaleMode = AutoScaleMode.Dpi;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(520, 520);

        _addApp = Ui.Button("Add…", (_, _) => EditApp(-1));
        _editApp = Ui.Button("Edit…", (_, _) => EditApp(Selected));
        _removeApp = Ui.Button("Remove", (_, _) => { if (Selected >= 0) { _appList.RemoveAt(Selected); FillApps(-1); } });
        _upApp = Ui.Button("Move Up", (_, _) => MoveApp(-1));
        _downApp = Ui.Button("Move Down", (_, _) => MoveApp(1));
        _signIn = Ui.Button("Sign In…", async (_, _) => await SignInOrOutAsync());

        var tabs = new TabControl { Dock = DockStyle.Fill };
        tabs.TabPages.Add(Page("Board", BoardTab()));
        tabs.TabPages.Add(Page("Apps", AppsTab()));
        tabs.TabPages.Add(Page("Printers", PrintersTab()));
        tabs.TabPages.Add(Page("Display", DisplayTab()));

        var ok = Ui.Button("OK", (_, _) => { if (Save()) Close(); });
        var cancel = Ui.Button("Cancel", (_, _) => Close());
        var apply = Ui.Button("Apply", (_, _) => Save());
        AcceptButton = ok;
        CancelButton = cancel;
        var buttons = new FlowLayoutPanel { FlowDirection = FlowDirection.RightToLeft, Dock = DockStyle.Bottom, AutoSize = true, Padding = new Padding(8) };
        buttons.Controls.AddRange([apply, cancel, ok]);

        Controls.Add(tabs);
        Controls.Add(buttons);
        LoadValues();
        Theme.Attach(this);

        _app.StatusChanged += OnStatus;
        FormClosed += (_, _) => _app.StatusChanged -= OnStatus;
        _ = RefreshPrintersAsync();
    }

    static TabPage Page(string title, Control content)
    {
        var p = new TabPage(title) { UseVisualStyleBackColor = true };
        p.Controls.Add(content);
        return p;
    }

    // ---------- Board ----------

    Control BoardTab() => Ui.Stack(
        Ui.Heading("Connection"),
        _boardStatus,
        _firmware,
        Ui.Heading("Address"),
        _address,
        Ui.Hint("Leave empty and Desk Buddy is found automatically as desk-buddy.local, or over USB. " +
                "If it isn't found (some networks and firewalls block this), enter the address shown in Desk Buddy's Settings, like 192.168.1.40."),
        Ui.Heading("Pairing"),
        Ui.Hint("Unpair to connect a different Desk Buddy or to pair again. Desk Buddy will show a new code."),
        Ui.Button("Unpair This PC…", (_, _) =>
        {
            if (MessageBox.Show(this, "Unpair this PC from Desk Buddy?\n\nYou'll need to enter a new code from Desk Buddy's screen to connect again.",
                    "Unpair Desk Buddy", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) == DialogResult.Yes)
                _app.Unpair();
        }));

    void OnStatus()
    {
        if (IsHandleCreated) BeginInvoke(UpdateBoard);
    }

    void UpdateBoard()
    {
        _boardStatus.Text = _app.StatusText;
        _firmware.Text = _app.BoardFirmware is { } fw ? $"Firmware {fw}" : "Firmware: not connected";
    }

    // ---------- Apps ----------

    Control AppsTab()
    {
        _apps.Columns.Add("Name", 140);
        _apps.Columns.Add("Opens", 280);
        _apps.SelectedIndexChanged += (_, _) => UpdateAppButtons();
        _apps.DoubleClick += (_, _) => EditApp(Selected);
        return Ui.Stack(
            Ui.Hint($"Up to {Config.MaxApps} buttons on Desk Buddy's PC page, in this order."),
            _apps,
            Ui.Row(_addApp, _editApp, _removeApp),
            Ui.Row(_upApp, _downApp));
    }

    int Selected => _apps.SelectedIndices.Count > 0 ? _apps.SelectedIndices[0] : -1;

    void FillApps(int select)
    {
        _apps.BeginUpdate();
        _apps.Items.Clear();
        foreach (var a in _appList) _apps.Items.Add(new ListViewItem([a.Name, a.Target]));
        if (select >= 0 && select < _apps.Items.Count) _apps.Items[select].Selected = true;
        _apps.EndUpdate();
        UpdateAppButtons();
    }

    void UpdateAppButtons()
    {
        int i = Selected;
        _addApp.Enabled = _appList.Count < Config.MaxApps;
        _editApp.Enabled = _removeApp.Enabled = i >= 0;
        _upApp.Enabled = i > 0;
        _downApp.Enabled = i >= 0 && i < _appList.Count - 1;
    }

    void EditApp(int index)
    {
        if (index < 0 && _appList.Count >= Config.MaxApps) return;
        using var d = new AppEditDialog(index >= 0 ? _appList[index] : null);
        if (d.ShowDialog(this) != DialogResult.OK || d.Result is null) return;
        if (index >= 0) _appList[index] = d.Result;
        else { _appList.Add(d.Result); index = _appList.Count - 1; }
        FillApps(index);
    }

    void MoveApp(int delta)
    {
        int i = Selected, j = i + delta;
        if (i < 0 || j < 0 || j >= _appList.Count) return;
        (_appList[i], _appList[j]) = (_appList[j], _appList[i]);
        FillApps(j);
    }

    // ---------- Printers ----------

    Control PrintersTab()
    {
        _moonKey.UseSystemPasswordChar = true;
        _region.Items.AddRange(["Global", "China"]);
        _printer.DisplayMember = nameof(PrinterChoice.Label);
        var test = Ui.Button("Test", async (s, _) =>
        {
            var b = (Button)s!;
            b.Enabled = false;
            _moonStatus.ForeColor = Theme.SecondaryText;
            _moonStatus.Text = "Testing…";
            var r = await MoonrakerProbe.TestAsync(_app.Http, _moonUrl.Text, _moonKey.Text);
            Ui.Report(_moonStatus, r.Ok, r.Message);
            b.Enabled = true;
        });
        return Ui.Stack(
            Ui.Heading("Klipper printer (Moonraker)"),
            Ui.Text("Address"), Ui.Row(_moonUrl, test),
            Ui.Text("API key"), _moonKey,
            Ui.Hint("Desk Buddy talks to Moonraker directly over your network. The key is stored encrypted on this PC."),
            _moonStatus,
            Ui.Heading("Bambu Lab printer"),
            _bambuStatus,
            Ui.Row(Ui.Text("Region"), _region),
            Ui.Row(_signIn),
            Ui.Text("Printer shown on Desk Buddy"), _printer,
            Ui.Hint("Status only (no camera), from your Bambu Lab account. Your printer stays in cloud mode."),
            _bambuNote);
    }

    sealed record PrinterChoice(string Serial, string Label);

    async Task RefreshPrintersAsync()
    {
        var signedIn = _app.Bambu.Tokens is not null;
        _bambuStatus.Text = signedIn ? "Signed in." : "Not signed in.";
        _signIn.Text = signedIn ? "Sign Out" : "Sign In…";
        _region.Enabled = !signedIn;
        _printer.Items.Clear();
        _printer.Enabled = signedIn;
        if (!signedIn) { _bambuNote.Text = ""; return; }
        IReadOnlyList<BambuDevice> devices;
        try { devices = await _app.Bambu.DevicesAsync(); }
        catch (Exception) { devices = []; }
        foreach (var d in devices)
            _printer.Items.Add(new PrinterChoice(d.Serial, $"{d.Name} ({d.Model}){(d.Online ? "" : " – offline")}"));
        var current = _printer.Items.Cast<PrinterChoice>().FirstOrDefault(p => p.Serial == _config.BambuSerial);
        if (current is null && _printer.Items.Count == 1) current = (PrinterChoice?)_printer.Items[0];
        _printer.SelectedItem = current;
        if (devices.Count == 0) Ui.Report(_bambuNote, false, "No printers found on this Bambu Lab account.");
        else _bambuNote.Text = "";
    }

    async Task SignInOrOutAsync()
    {
        if (_app.Bambu.Tokens is not null)
        {
            if (MessageBox.Show(this, "Sign out of Bambu Lab? Desk Buddy will stop showing the Bambu printer.",
                    "Sign Out", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes)
                return;
            _app.Bambu.SignOut();
            _config.BambuSerial = null;
            await _app.SettingsSavedAsync(addressChanged: false);
        }
        else
        {
            _app.UseBambuRegion(_region.SelectedIndex == 1 ? "china" : "global");
            using var d = new BambuSignInDialog(_app.Bambu);
            d.ShowDialog(this);
        }
        await RefreshPrintersAsync();
    }

    // ---------- Display ----------

    Control DisplayTab()
    {
        _brightness.ValueChanged += (_, _) => _brightnessValue.Text = $"{_brightness.Value * 100 / 255}%";
        foreach (var c in DimChoices) _dim.Items.Add(c.Label);
        return Ui.Stack(
            Ui.Heading("Brightness"),
            Ui.Row(_brightness, _brightnessValue),
            Ui.Heading("Dim when idle"),
            _dim,
            Ui.Hint("Desk Buddy dims its screen when nobody has touched it for this long, and wakes at a touch."));
    }

    // ---------- load / save ----------

    void LoadValues()
    {
        UpdateBoard();
        _address.Text = _config.ManualAddress ?? "";
        FillApps(-1);
        _moonUrl.Text = _config.MoonrakerUrl ?? "";
        _moonKey.Text = _config.MoonrakerKey ?? "";
        _region.SelectedIndex = string.Equals(_config.BambuRegion, "china", StringComparison.OrdinalIgnoreCase) ? 1 : 0;
        _brightness.Value = Math.Clamp((int)_config.Brightness, _brightness.Minimum, _brightness.Maximum);
        _brightnessValue.Text = $"{_brightness.Value * 100 / 255}%";
        int dim = Array.FindIndex(DimChoices, c => c.Seconds == _config.IdleDimS);
        if (dim < 0)
        {
            _dim.Items.Add($"After {_config.IdleDimS} seconds");
            dim = _dim.Items.Count - 1;
        }
        _dim.SelectedIndex = dim;
    }

    bool Save()
    {
        var url = _moonUrl.Text.Trim();
        if (url.Length > 0 && !(Uri.TryCreate(url, UriKind.Absolute, out var u) && u.Scheme is "http" or "https"))
        {
            Ui.Report(_moonStatus, false, "Enter the printer's address, like http://192.168.1.50:7125");
            return false;
        }
        var address = _address.Text.Trim();
        bool addressChanged = !string.Equals(address, _config.ManualAddress ?? "", StringComparison.OrdinalIgnoreCase);

        _config.ManualAddress = address.Length > 0 ? address : null;
        _config.Apps = _appList.ToList();
        _config.MoonrakerUrl = url.Length > 0 ? url : null;
        _config.MoonrakerKey = _moonKey.Text.Trim() is { Length: > 0 } k ? k : null;
        if (_printer.SelectedItem is PrinterChoice p) _config.BambuSerial = p.Serial;
        _config.Brightness = (byte)_brightness.Value;
        if (_dim.SelectedIndex >= 0 && _dim.SelectedIndex < DimChoices.Length) _config.IdleDimS = DimChoices[_dim.SelectedIndex].Seconds;

        _ = _app.SettingsSavedAsync(addressChanged);
        return true;
    }
}
