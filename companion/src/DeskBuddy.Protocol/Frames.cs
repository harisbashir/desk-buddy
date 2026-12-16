using System.Buffers.Binary;

namespace DeskBuddy.Protocol;

/// <summary>Binary frames: kind (1 byte), id (4 bytes LE), payload.</summary>
public static class Frames
{
    public const int HeaderBytes = 5;
    public const int ArtSize = 96;
    public const int IconSize = 48;
    public const int ArtBytes = ArtSize * ArtSize * 2;
    public const int IconBytes = IconSize * IconSize * 2;
    public const int MaxOtaChunk = 4096;

    public static byte[] Art(uint id, ReadOnlySpan<byte> rgb565) => Build(0x01, id, rgb565, ArtBytes);
    public static byte[] Icon(uint id, ReadOnlySpan<byte> rgb565) => Build(0x02, id, rgb565, IconBytes);

    /// <summary>One OTA chunk; <paramref name="offset"/> is the byte offset in the image.</summary>
    public static byte[] OtaChunk(uint offset, ReadOnlySpan<byte> data)
    {
        if (data.Length is 0 or > MaxOtaChunk) throw new ArgumentException($"OTA chunk must be 1–{MaxOtaChunk} bytes", nameof(data));
        return Build(0x03, offset, data, data.Length);
    }

    static byte[] Build(byte kind, uint id, ReadOnlySpan<byte> payload, int expected)
    {
        if (payload.Length != expected) throw new ArgumentException($"payload must be {expected} bytes", nameof(payload));
        var f = new byte[HeaderBytes + payload.Length];
        f[0] = kind;
        BinaryPrimitives.WriteUInt32LittleEndian(f.AsSpan(1), id);
        payload.CopyTo(f.AsSpan(HeaderBytes));
        return f;
    }
}

public static class Rgb565
{
    /// <summary>RGBA8888 → RGB565 little-endian (LVGL with LV_COLOR_16_SWAP 0).</summary>
    public static byte[] FromRgba(ReadOnlySpan<byte> rgba, int w, int h)
    {
        if (rgba.Length != w * h * 4) throw new ArgumentException("rgba must be w*h*4 bytes", nameof(rgba));
        var out565 = new byte[w * h * 2];
        for (int i = 0, o = 0; i < rgba.Length; i += 4, o += 2)
        {
            int a = rgba[i + 3];
            // Composite over black so transparent icon corners match the dark UI.
            int r = rgba[i] * a / 255, g = rgba[i + 1] * a / 255, b = rgba[i + 2] * a / 255;
            ushort v = (ushort)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
            out565[o] = (byte)v;
            out565[o + 1] = (byte)(v >> 8);
        }
        return out565;
    }
}
