using DeskBuddy.Core.Bambu;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Tests;

public class BambuModelTests
{
    static string Fixture(string name) => File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Fixtures", name));

    static BambuModel Pushall()
    {
        var m = new BambuModel();
        m.Merge(Fixture("bambu_pushall.json"));
        return m;
    }

    [Fact]
    public void Fresh_IsNotSetUp()
    {
        Assert.Equal(BambuStatus.NotSetUp, new BambuModel().Status);
    }

    [Fact]
    public void Pushall_FillsEverything()
    {
        var s = Pushall().Status;
        Assert.Equal(BambuPhase.Printing, s.Phase);
        Assert.Equal("Cable clip v2", s.File);
        Assert.Equal(42, s.Pct);
        Assert.Equal(73, s.RemainMin);
        Assert.Equal(57, s.Layer);
        Assert.Equal(210, s.Layers);
        Assert.Equal(219.94f, s.Nozzle, 2);
        Assert.Equal(220f, s.NozzleTarget, 2);
        Assert.Equal(64.97f, s.Bed, 2);
        Assert.Equal(65f, s.BedTarget, 2);
        Assert.Equal(0xFF000000u, s.Color);  // slot 1 is black: alpha set, so not "none"
        Assert.Equal("", s.Error);
        Assert.False(s.TokenExpired);
    }

    [Fact]
    public void Delta_KeepsUnmentionedFields()
    {
        var m = Pushall();
        m.Merge(Fixture("bambu_delta.json"));
        var s = m.Status;
        Assert.Equal(43, s.Pct);
        Assert.Equal(71, s.RemainMin);
        Assert.Equal(58, s.Layer);
        Assert.Equal(220.12f, s.Nozzle, 2);
        Assert.Equal(BambuPhase.Printing, s.Phase);
        Assert.Equal("Cable clip v2", s.File);
        Assert.Equal(210, s.Layers);
        Assert.Equal(65f, s.BedTarget, 2);
        Assert.Equal(0xFF000000u, s.Color);
    }

    [Fact]
    public void TrayChange_UsesCachedColours()
    {
        var m = Pushall();
        m.Merge("""{"print":{"ams":{"tray_now":"0"}}}""");
        Assert.Equal(0xFFFF6A13u, m.Status.Color);
        m.Merge("""{"print":{"ams":{"tray_now":"254"}}}""");
        Assert.Equal(0xFF00AE42u, m.Status.Color);  // external spool
        m.Merge("""{"print":{"ams":{"tray_now":"255"}}}""");
        Assert.Equal(0u, m.Status.Color);
    }

    [Theory]
    [InlineData("IDLE", BambuPhase.Idle)]
    [InlineData("PREPARE", BambuPhase.Preparing)]
    [InlineData("SLICING", BambuPhase.Preparing)]
    [InlineData("RUNNING", BambuPhase.Printing)]
    [InlineData("PAUSE", BambuPhase.Paused)]
    [InlineData("FINISH", BambuPhase.Finished)]
    [InlineData("FAILED", BambuPhase.Failed)]
    [InlineData("SOMETHING_NEW", BambuPhase.Idle)]  // unknown future state: present, not printing
    public void GcodeStates(string state, BambuPhase phase)
    {
        var m = new BambuModel();
        m.Merge($$$"""{"print":{"gcode_state":"{{{state}}}","mc_percent":5}}""");
        Assert.Equal(phase, m.Status.Phase);
        Assert.Equal(5, m.Status.Pct);
    }

    [Fact]
    public void AnyReport_ProvesThePrinterIsThere()
    {
        var m = new BambuModel();
        m.SetOffline();
        m.Merge("""{"print":{"nozzle_temper":25.5}}""");
        Assert.Equal(BambuPhase.Idle, m.Status.Phase);
    }

    [Fact]
    public void SetOffline_KeepsNothingStale()
    {
        var m = Pushall();
        m.SetOffline();
        Assert.Equal(BambuStatus.NotSetUp with { Phase = BambuPhase.Offline }, m.Status);
    }

    [Fact]
    public void Hms_ErrorTextAndClear()
    {
        var m = new BambuModel();
        m.Merge("""{"print":{"hms":[{"attr":117473280,"code":131073},{"attr":1,"code":2}]}}""");
        Assert.Equal("HMS 0700_8000_0002_0001", m.Status.Error);
        m.Merge("""{"print":{"hms":[]}}""");
        Assert.Equal("", m.Status.Error);
    }

    [Fact]
    public void Malformed_Ignored()
    {
        var m = Pushall();
        m.Merge("""{"print":{"mc_percent":99,""");
        m.Merge("");
        m.Merge("""{"info":{"command":"get_version"}}""");
        m.Merge("[1,2]");
        m.Merge("""{"print":{"mc_percent":"abc","layer_num":{"x":1}}}""");
        Assert.Equal(42, m.Status.Pct);
        Assert.Equal(57, m.Status.Layer);
        Assert.Equal(BambuPhase.Printing, m.Status.Phase);
    }

    [Fact]
    public void LongName_Truncated()
    {
        var m = new BambuModel();
        m.Merge($$$"""{"print":{"subtask_name":"{{{new string('a', 200)}}}"}}""");
        Assert.Equal(63, m.Status.File.Length);  // the board keeps 63 bytes
    }
}
