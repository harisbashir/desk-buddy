using System.Globalization;
using System.Security.Cryptography;
using System.Text;

namespace DeskYolk.Protocol;

public static class Pairing
{
    // From the project's old name; kept so boards and apps on either side of the rename still pair.
    const string Suffix = "deskbuddy-v1";

    /// <summary>key = HMAC-SHA256(key = code as decimal ASCII, msg = client nonce).</summary>
    public static byte[] DeriveKey(int code, string clientNonce) =>
        HMACSHA256.HashData(Encoding.ASCII.GetBytes(code.ToString(CultureInfo.InvariantCulture)), Encoding.ASCII.GetBytes(clientNonce));

    /// <summary>Lowercase hex of HMAC-SHA256(key, board nonce ‖ "deskbuddy-v1").</summary>
    public static string Mac(byte[] key, string boardNonce) =>
        Convert.ToHexString(HMACSHA256.HashData(key, Encoding.ASCII.GetBytes(boardNonce + Suffix))).ToLowerInvariant();

    public static string NewNonce() => Convert.ToHexString(RandomNumberGenerator.GetBytes(16)).ToLowerInvariant();
}
