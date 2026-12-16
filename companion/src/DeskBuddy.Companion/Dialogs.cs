using DeskBuddy.Core;
using DeskBuddy.Core.Bambu;

namespace DeskBuddy.Companion;

/// <summary>"Enter the 6-digit code shown on Desk Buddy."</summary>
sealed class PairDialog : Form
{
    readonly TextBox _code = Ui.Field(120, "123456");
    readonly Label _status = Ui.Status();
    readonly Button _pair;

    public PairDialog(Func<int, Task<bool>> pair)
    {
        Ui.SetupDialog(this, "Pair with Desk Buddy");
        TopMost = true;
        ShowInTaskbar = true;
        StartPosition = FormStartPosition.CenterScreen;
        _code.MaxLength = 7;
        _code.Font = new Font(Font.FontFamily, 14f);
        _pair = Ui.Button("Pair");
        var cancel = Ui.Button("Cancel");
        cancel.DialogResult = DialogResult.Cancel;
        AcceptButton = _pair;
        CancelButton = cancel;
        _pair.Click += async (_, _) =>
        {
            var digits = new string(_code.Text.Where(char.IsDigit).ToArray());
            if (digits.Length != 6) { Ui.Report(_status, false, "The code has 6 digits."); return; }
            _pair.Enabled = false;
            _status.Text = "Pairing…";
            _status.ForeColor = Theme.SecondaryText;
            bool ok = await pair(int.Parse(digits));
            _pair.Enabled = true;
            if (ok) { DialogResult = DialogResult.OK; Close(); }
            else Ui.Report(_status, false, "That code didn't work. Check the code on Desk Buddy's screen and try again.");
        };
        Controls.Add(Ui.Stack(
            Ui.Text("Enter the 6-digit code shown on Desk Buddy."),
            _code, _status,
            Ui.Row(_pair, cancel)));
    }
}

/// <summary>Adds or edits one launcher button.</summary>
sealed class AppEditDialog : Form
{
    readonly TextBox _name = Ui.Field(300, "Spotify");
    readonly TextBox _target = Ui.Field(300, @"spotify:  or  C:\Program Files\App\app.exe");
    readonly TextBox _args = Ui.Field(300);
    readonly TextBox _icon = Ui.Field(300, "Optional");
    readonly Label _status = Ui.Status();

    public AppEntry? Result { get; private set; }

    public AppEditDialog(AppEntry? app)
    {
        Ui.SetupDialog(this, app is null ? "Add App" : "Edit App");
        _name.Text = app?.Name ?? "";
        _target.Text = app?.Target ?? "";
        _args.Text = app?.Args ?? "";
        _icon.Text = app?.IconPath ?? "";
        _name.MaxLength = 24;

        var browse = Ui.Button("Browse…", (_, _) =>
        {
            using var d = new OpenFileDialog { Filter = "Programs and shortcuts|*.exe;*.lnk|All files|*.*" };
            if (d.ShowDialog(this) != DialogResult.OK) return;
            _target.Text = d.FileName;
            if (_name.Text.Length == 0) _name.Text = Path.GetFileNameWithoutExtension(d.FileName);
        });
        var browseIcon = Ui.Button("Browse…", (_, _) =>
        {
            using var d = new OpenFileDialog { Filter = "Images and programs|*.png;*.ico;*.jpg;*.bmp;*.exe|All files|*.*" };
            if (d.ShowDialog(this) == DialogResult.OK) _icon.Text = d.FileName;
        });
        var ok = Ui.Button("OK", (_, _) =>
        {
            if (_name.Text.Trim().Length == 0) { Ui.Report(_status, false, "Give the button a name."); return; }
            if (_target.Text.Trim().Length == 0) { Ui.Report(_status, false, "Choose a program or enter a link."); return; }
            Result = new AppEntry(_name.Text.Trim(), _target.Text.Trim(),
                _args.Text.Trim() is { Length: > 0 } a ? a : null,
                _icon.Text.Trim() is { Length: > 0 } i ? i : null);
            DialogResult = DialogResult.OK;
            Close();
        });
        var cancel = Ui.Button("Cancel");
        cancel.DialogResult = DialogResult.Cancel;
        AcceptButton = ok;
        CancelButton = cancel;

        Controls.Add(Ui.Stack(
            Ui.Text("Name"), _name,
            Ui.Text("Program or link"), Ui.Row(_target, browse),
            Ui.Hint("A program, or a link such as spotify:, whatsapp: or https://mail.google.com/"),
            Ui.Text("Arguments (optional)"), _args,
            Ui.Text("Icon (optional)"), Ui.Row(_icon, browseIcon),
            Ui.Hint("Leave empty to use the program's own icon."),
            _status,
            Ui.Row(ok, cancel)));
    }
}

/// <summary>Bambu sign-in: email + password, then an emailed code or an authenticator code if Bambu asks.</summary>
sealed class BambuSignInDialog : Form
{
    readonly BambuAuth _auth;
    readonly TextBox _email = Ui.Field(300, "name@example.com");
    readonly TextBox _password = Ui.Field(300);
    readonly TextBox _code = Ui.Field(140, "123456");
    readonly Label _codeLabel = Ui.Text("");
    readonly FlowLayoutPanel _codeRow;
    readonly Label _status = Ui.Status();
    readonly Button _go;
    string? _tfaKey;
    bool _awaitingEmailCode;

    public BambuSignInDialog(BambuAuth auth)
    {
        _auth = auth;
        Ui.SetupDialog(this, "Sign In to Bambu Lab");
        _password.UseSystemPasswordChar = true;
        _go = Ui.Button("Sign In");
        var cancel = Ui.Button("Cancel");
        cancel.DialogResult = DialogResult.Cancel;
        AcceptButton = _go;
        CancelButton = cancel;
        _codeRow = Ui.Stack(_codeLabel, _code);
        _codeRow.Padding = Padding.Empty;
        _codeRow.Dock = DockStyle.None;
        _codeRow.Visible = false;
        _go.Click += async (_, _) => await GoAsync();

        Controls.Add(Ui.Stack(
            Ui.Text("Email"), _email,
            Ui.Text("Password"), _password,
            Ui.Hint("Your password is sent to Bambu Lab once and never saved. Desk Buddy keeps only the sign-in token, encrypted for your Windows account."),
            _codeRow, _status,
            Ui.Row(_go, cancel)));
    }

    async Task GoAsync()
    {
        _go.Enabled = false;
        _status.ForeColor = Theme.SecondaryText;
        _status.Text = "Signing in…";
        LoginStep step;
        if (_tfaKey is not null) step = await _auth.SubmitTotpAsync(_tfaKey, _code.Text);
        else if (_awaitingEmailCode) step = await _auth.SubmitCodeAsync(_email.Text.Trim(), _code.Text);
        else
        {
            if (_email.Text.Trim().Length == 0 || _password.Text.Length == 0)
            {
                _go.Enabled = true;
                Ui.Report(_status, false, "Enter your Bambu Lab email and password.");
                return;
            }
            step = await _auth.LoginAsync(_email.Text.Trim(), _password.Text);
        }
        _go.Enabled = true;
        switch (step)
        {
            case LoginStep.Done:
                _password.Clear();
                DialogResult = DialogResult.OK;
                Close();
                break;
            case LoginStep.NeedsEmailCode:
                _password.Clear();
                _awaitingEmailCode = true;
                ShowCode("Bambu emailed you a code. Enter it here.");
                break;
            case LoginStep.NeedsTotp t:
                _password.Clear();
                _tfaKey = t.TfaKey;
                ShowCode("Enter the code from your authenticator app.");
                break;
            case LoginStep.Failed f:
                Ui.Report(_status, false, f.Message);
                break;
        }
    }

    void ShowCode(string prompt)
    {
        _email.Enabled = _password.Enabled = false;
        _codeLabel.Text = prompt;
        _codeRow.Visible = true;
        _code.Clear();
        _code.Focus();
        _go.Text = "Continue";
        _status.Text = "";
    }
}
