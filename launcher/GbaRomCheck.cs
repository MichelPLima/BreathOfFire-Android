using System.Security.Cryptography;
using System.Text;

/// <summary>
/// The optional GBA ROM for the GBA battle UI: Breath of Fire (USA) for Game Boy Advance. The game reads its battle
/// panels from the player's own file at start-up (src/bof_gbaui.c); nothing of it is copied, stored or shipped. Only
/// the USA ROM is accepted: the asset offsets are the USA ones.
/// </summary>
public static class GbaRomCheck
{
    public const string FileName = "Breath of Fire (USA).gba";
    public const string Sha256 = "3289aec193497c86c3c769b42c1024a1d491d48f15b90fcb58910dca0a79647a";
    public const string GameCode = "ABFE";
    public const long Size = 4194304;

    public enum Kind { NotSet, Usa, Other, Unreadable }
    public sealed record Result(Kind Kind, string Message);

    private static readonly object Gate = new();
    private static (string Key, Result Value)? cache;

    public static Result Check(string? path)
    {
        if (string.IsNullOrWhiteSpace(path))
            return new(Kind.NotSet, "Optional: your own Breath of Fire (USA) Game Boy Advance ROM, for the GBA battle UI.");
        if (!Path.IsPathFullyQualified(path) || !File.Exists(path))
            return new(Kind.Unreadable, "GBA ROM not found: " + path);
        string key;
        try { var info = new FileInfo(path); key = info.FullName + "|" + info.Length + "|" + info.LastWriteTimeUtc.Ticks; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return new(Kind.Unreadable, "Cannot read the GBA ROM: " + error.Message); }
        lock (Gate) if (cache is { } hit && hit.Key == key) return hit.Value;
        Result result;
        try
        {
            var bytes = File.ReadAllBytes(path);
            result = Identify(bytes);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            result = new(Kind.Unreadable, "Cannot read the GBA ROM: " + error.Message);
        }
        lock (Gate) cache = (key, result);
        return result;
    }

    /// <summary>The verdict on a file's bytes (the size, the header's game code, then the SHA-256).</summary>
    public static Result Identify(byte[] bytes)
    {
        var code = bytes.Length >= 0xB0 ? Encoding.ASCII.GetString(bytes, 0xAC, 4) : "";
        var printable = code.Length == 4 && code.All(ch => ch >= ' ' && ch < 0x7F) ? code : "none";
        if (bytes.Length != Size || code != GameCode)
            return new(Kind.Other, $"Not the Breath of Fire (USA) GBA ROM: its game code is {printable} and its size {bytes.Length:N0} bytes; the USA ROM's code is {GameCode}, 4 MiB. The European ROM is not supported.");
        if (Convert.ToHexString(SHA256.HashData(bytes)).ToLowerInvariant() != Sha256)
            return new(Kind.Other, $"Not a clean Breath of Fire (USA) GBA ROM: the game code is {GameCode}, but the contents differ (a bad dump or a patched file). Use a clean, unpatched dump.");
        return new(Kind.Usa, "GBA ROM verified: Breath of Fire (USA), " + GameCode + ".");
    }
}
