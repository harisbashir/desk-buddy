using System.Text.Json;
using DeskBuddy.Protocol;

namespace DeskBuddy.Protocol.Tests;

public class ProtocolTests
{
    static JsonElement Parse(string json) => JsonDocument.Parse(json).RootElement;

    [Fact]
    public void Encode_Stats_OmitsNullCpuTemp()
    {
        var json = Codec.Encode(new PcStats(12.5f, null, 30, 61, 12000, 32768, 2048, 12288, "RTX 4070"));
        var root = Parse(json);
        Assert.Equal("stats", root.GetProperty("t").GetString());
        Assert.False(root.TryGetProperty("cpu_temp", out _));
        Assert.Equal(12.5, root.GetProperty("cpu_load").GetDouble());
        Assert.Equal(61, root.GetProperty("gpu_temp").GetDouble());
        Assert.Equal(32768u, root.GetProperty("ram_total_mb").GetUInt32());
        Assert.Equal("RTX 4070", root.GetProperty("gpu_name").GetString());
    }

    [Fact]
    public void Encode_Config_NestsGroupsAndMapsRegion()
    {
        var json = Codec.Encode(new BoardConfig("http://printer.local:7125", "", new BambuConfig("tok", "42", "SER", "global"), 200, 300));
        var root = Parse(json);
        Assert.Equal("config", root.GetProperty("t").GetString());
        Assert.Equal("http://printer.local:7125", root.GetProperty("moonraker").GetProperty("url").GetString());
        Assert.Equal("us", root.GetProperty("bambu").GetProperty("region").GetString());
        Assert.Equal(200, root.GetProperty("display").GetProperty("brightness").GetInt32());
        Assert.Equal(300, root.GetProperty("display").GetProperty("idle_dim_s").GetInt32());
    }

    [Fact]
    public void Encode_Config_OmitsAbsentGroups()
    {
        var root = Parse(Codec.Encode(new BoardConfig(null, null, null, 120, null)));
        Assert.False(root.TryGetProperty("moonraker", out _));
        Assert.False(root.TryGetProperty("bambu", out _));
        Assert.False(root.GetProperty("display").TryGetProperty("idle_dim_s", out _));
    }

    [Fact]
    public void Decode_Cmd_AppLaunch_ReadsSlot()
    {
        var msg = Codec.Decode("""{"t":"cmd","cmd":"app.launch","slot":2}""");
        var cmd = Assert.IsType<CmdMessage>(msg);
        Assert.Equal("app.launch", cmd.Command.Cmd);
        Assert.Equal(2, cmd.Command.Slot);
        Assert.Null(cmd.Command.Value);
    }

    [Fact]
    public void Decode_Hello_ReadsNonceVersionFw()
    {
        var msg = Assert.IsType<HelloMessage>(Codec.Decode(
            """{"t":"hello","v":1,"fw":"0.1.0","nonce":"9f2c4b7e01d35a68c0e4f1a2b3c4d5e6","paired":true}"""));
        Assert.Equal("9f2c4b7e01d35a68c0e4f1a2b3c4d5e6", msg.Nonce);
        Assert.Equal(1, msg.Version);
        Assert.Equal("0.1.0", msg.Fw);
        Assert.True(msg.Paired);
    }

    [Theory]
    [InlineData("""{"t":"ota_progress","pct":42}""", typeof(OtaProgressMessage))]
    [InlineData("""{"t":"ota_done"}""", typeof(OtaDoneMessage))]
    [InlineData("""{"t":"auth_ok"}""", typeof(AuthOkMessage))]
    [InlineData("""{"t":"paired"}""", typeof(PairedMessage))]
    [InlineData("""{"t":"pair_code","digits":6,"expires_s":120}""", typeof(PairCodeMessage))]
    [InlineData("""{"t":"state","fw":"0.1.0","rssi":-58,"uptime_s":3600,"heap":81234}""", typeof(StateMessage))]
    [InlineData("""{"t":"error","code":"busy"}""", typeof(ErrorMessage))]
    public void Decode_BoardReplies(string json, Type expected) => Assert.IsType(expected, Codec.Decode(json));

    [Theory]
    [InlineData("""{"t":"teleport"}""")]
    [InlineData("""not json""")]
    [InlineData("""[1,2]""")]
    [InlineData("""{"x":1}""")]
    public void Decode_UnknownType_ReturnsUnknown(string json) => Assert.IsType<UnknownMessage>(Codec.Decode(json));

    [Fact]
    public void Pairing_KnownVector_MatchesFirmware()
    {
        var key = Enumerable.Range(0, 32).Select(i => (byte)i).ToArray();
        Assert.Equal("5307f8dbf6502f6902556d4bb5ecac10b1ed5666c5cd08dab8ace1d813ca2cda", Pairing.Mac(key, "0123456789abcdef"));
        Assert.Equal("77ada289ffb9318a53a087b097970a068fb60046d95de4ba1f9f51f80552e623",
            Convert.ToHexString(Pairing.DeriveKey(123456, "00112233445566778899aabbccddeeff")).ToLowerInvariant());
    }

    [Fact]
    public void Frames_Art_HeaderLayout()
    {
        var payload = new byte[Frames.ArtBytes];
        var f = Frames.Art(0x01020304, payload);
        Assert.Equal(5 + 18432, f.Length);
        Assert.Equal(new byte[] { 0x01, 0x04, 0x03, 0x02, 0x01 }, f[..5]);
    }

    [Fact]
    public void Frames_OtaChunk_IdIsByteOffset()
    {
        var f = Frames.OtaChunk(8192, new byte[] { 0xAA });
        Assert.Equal(new byte[] { 0x03, 0x00, 0x20, 0x00, 0x00, 0xAA }, f);
    }

    [Fact]
    public void Frames_Art_WrongSize_Throws() => Assert.Throws<ArgumentException>(() => Frames.Art(1, new byte[10]));

    [Fact]
    public void Rgb565_PureRed_Is_F800()
    {
        var px = Rgb565.FromRgba(new byte[] { 255, 0, 0, 255 }, 1, 1);
        Assert.Equal(new byte[] { 0x00, 0xF8 }, px);
    }
}
