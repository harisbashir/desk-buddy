namespace DeskBuddy.Core.Bambu;

/// <summary>Bambu Cloud session. <see cref="Refresh"/> may be empty (the 2FA sign-in returns none).</summary>
public sealed record BambuTokens(string Access, string Refresh, DateTimeOffset Expires, string Uid);

public sealed record BambuDevice(string Serial, string Name, string Model, bool Online);

/// <summary>Where the tokens live between runs. Never holds the password or the email.</summary>
public interface ITokenStore
{
    BambuTokens? Load();
    void Save(BambuTokens tokens);
    void Clear();
}
