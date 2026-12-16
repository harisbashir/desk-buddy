using System.Security.Cryptography;
using System.Text.Json;
using DeskBuddy.Core.Bambu;

namespace DeskBuddy.Companion.Windows;

/// <summary>Bambu tokens encrypted for the current Windows user (DPAPI) in %LOCALAPPDATA%\DeskBuddy\bambu.bin.</summary>
public sealed class DpapiTokenStore(string? path = null) : ITokenStore
{
    static readonly byte[] Entropy = "DeskBuddy.Bambu.v1"u8.ToArray();
    readonly string _path = path ?? Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "DeskBuddy", "bambu.bin");

    public BambuTokens? Load()
    {
        try
        {
            if (!File.Exists(_path)) return null;
            var plain = ProtectedData.Unprotect(File.ReadAllBytes(_path), Entropy, DataProtectionScope.CurrentUser);
            return JsonSerializer.Deserialize<BambuTokens>(plain);
        }
        catch (Exception) { return null; }  // unreadable (other user, corrupt): sign in again
    }

    public void Save(BambuTokens tokens)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(_path)!);
        var blob = ProtectedData.Protect(JsonSerializer.SerializeToUtf8Bytes(tokens), Entropy, DataProtectionScope.CurrentUser);
        var tmp = _path + ".tmp";
        File.WriteAllBytes(tmp, blob);
        File.Move(tmp, _path, overwrite: true);
    }

    public void Clear()
    {
        try { File.Delete(_path); } catch (IOException) { }
    }
}
