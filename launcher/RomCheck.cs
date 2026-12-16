using Companion.Launcher.Core;

/// <summary>
/// The ROM this port plays: Breath of Fire (USA). The numbers mirror rom_identity.txt at the repo root. Only the
/// player's own file is read; nothing is copied or stored.
/// </summary>
public static class RomCheck
{
    public const string FileName = "Breath of Fire (USA).sfc";
    public const string Sha256 = "cbc496a7879ba78f32c51c3df4ba1a1a42f17d78d48a39ea9c709d1ad18cb8df";
    public const string Md5 = "cdef890e99a0fb62c4d449d867c4244a";
    public const long Size = 1572864;
    /// <summary>RetroAchievements game 449; the USA dump is one of its supported hashes.</summary>
    public const int RetroAchievementsGameId = 449;

    public enum Kind { Missing, Usa, Other, Unreadable }
    public sealed record Result(Kind Kind, string Message, RomIdentityResult? Identity);

    private static readonly object Gate = new();
    private static (string Key, Result Value)? cache;

    /// <summary>Checks a ROM file. The answer is remembered until the file's path, size or time changes.</summary>
    public static Result Check(string path)
    {
        if (string.IsNullOrWhiteSpace(path) || !Path.IsPathFullyQualified(path) || !File.Exists(path))
            return new(Kind.Missing, "Choose your Breath of Fire (USA) ROM on the Game page, then Apply.", null);
        string key;
        try { var info = new FileInfo(path); key = info.FullName + "|" + info.Length + "|" + info.LastWriteTimeUtc.Ticks; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return new(Kind.Unreadable, "Cannot read the ROM: " + error.Message, null); }
        lock (Gate) if (cache is { } hit && hit.Key == key) return hit.Value;
        Result result;
        try
        {
            var identity = RomIdentity.Compute(path, CopierHeaderRule.Snes512);
            result = identity.Sha256 == Sha256
                ? new(Kind.Usa, "USA ROM verified.", identity)
                : new(Kind.Other, "This is not the Breath of Fire (USA) ROM. Use a clean, unpatched dump: translations are chosen on the Language page instead.", identity);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException)
        {
            result = new(Kind.Unreadable, "Cannot use this ROM: " + error.Message, null);
        }
        lock (Gate) cache = (key, result);
        return result;
    }

    /// <summary>The ROM's data without a copier header, for applying a translation patch.</summary>
    public static byte[] ReadData(string path)
    {
        var bytes = File.ReadAllBytes(path);
        return bytes.Length % 0x8000 == 0x200 ? bytes[0x200..] : bytes;
    }
}
