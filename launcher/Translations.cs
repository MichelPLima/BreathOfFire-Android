using System.Security.Cryptography;
using Companion.Launcher.Languages;

/// <summary>
/// The translations the game knows, mirroring the table in src/bof_lang.c: a patch counts only if applying it to the
/// player's USA ROM gives the pinned image. The game applies it itself at start-up; nothing here writes a ROM.
/// </summary>
public static class Translations
{
    public sealed record Entry(string Code, string Name, string Credit, bool Headered, string ImageSha256);

    public const string English = "en";

    public static readonly IReadOnlyList<Entry> All = new Entry[]
    {
        new("pt-BR", "Português (Brasil)", "Hexagon Traduções, v1.1", false, "c5aca4ca1266e450201cfb84531af2a151364156ed4e6fafc3d06dd14c2ed508"),
        new("fr", "Français", "Terminus Traduction, pre-final", false, "7447c91d804fddabb80f4bae4247d012d5aabe5b679e3914fa3516c264decad1"),
        new("it", "Italiano", "Clomax, v1.0 A (everything translated)", false, "9141f9ff1e3c4dabf5124dda63467fcaab872d83a5ad830a715ce6301002c1a2"),
        new("it-b", "Italiano (nomi in inglese)", "Clomax, v1.0 B (item, spell and enemy names in English)", false, "d8a8c8ad0a8806a4d7c724493b3474688afc1a1215af6b94ca9de0748e4793a0"),
        new("es", "Español", "Vegetal Translations, v1.3", true, "2e2fa9741e5e3bf1ef83817a01967962afb3a88fa935d08f0b30e6b824d103c4"),
    };

    public static string NameOf(string code) => code == English ? "English" : All.FirstOrDefault(entry => entry.Code == code)?.Name ?? code;

    /// <summary>Which translation <paramref name="patch"/> makes from <paramref name="rom"/> (headerless USA data), or null.</summary>
    public static Entry? Identify(byte[] rom, byte[] patch)
    {
        foreach (var entry in All)
        {
            var source = entry.Headered ? new byte[0x200].Concat(rom).ToArray() : rom;
            byte[] image;
            try { image = ApplyIps(source, patch); }
            catch (InvalidDataException) { return null; }
            if (entry.Headered)
            {
                if (image.Length < 0x200) continue;
                image = image[0x200..];
            }
            if (Convert.ToHexString(SHA256.HashData(image)).Equals(entry.ImageSha256, StringComparison.OrdinalIgnoreCase)) return entry;
        }
        return null;
    }

    /// <summary>Applies an IPS patch to a copy of <paramref name="source"/> (records, RLE records, the truncate extension).</summary>
    public static byte[] ApplyIps(byte[] source, byte[] patch)
    {
        if (patch.Length < 8 || patch[0] != 'P' || patch[1] != 'A' || patch[2] != 'T' || patch[3] != 'C' || patch[4] != 'H')
            throw new InvalidDataException("This is not an IPS patch.");
        var output = new List<byte>(source);
        void Write(int offset, ReadOnlySpan<byte> data)
        {
            while (output.Count < offset + data.Length) output.Add(0);
            for (var i = 0; i < data.Length; i++) output[offset + i] = data[i];
        }
        var at = 5;
        while (true)
        {
            if (at + 3 > patch.Length) throw new InvalidDataException("The IPS patch ends early.");
            if (patch[at] == 'E' && patch[at + 1] == 'O' && patch[at + 2] == 'F')
            {
                at += 3;
                if (at + 3 <= patch.Length)
                {
                    var size = patch[at] << 16 | patch[at + 1] << 8 | patch[at + 2];
                    if (size < output.Count) output.RemoveRange(size, output.Count - size);
                }
                return output.ToArray();
            }
            var offset = patch[at] << 16 | patch[at + 1] << 8 | patch[at + 2];
            if (at + 5 > patch.Length) throw new InvalidDataException("The IPS patch ends early.");
            var length = patch[at + 3] << 8 | patch[at + 4];
            at += 5;
            if (length > 0)
            {
                if (at + length > patch.Length) throw new InvalidDataException("The IPS patch ends early.");
                Write(offset, patch.AsSpan(at, length));
                at += length;
            }
            else
            {
                if (at + 3 > patch.Length) throw new InvalidDataException("The IPS patch ends early.");
                var run = patch[at] << 8 | patch[at + 1];
                var fill = Enumerable.Repeat(patch[at + 2], run).ToArray();
                Write(offset, fill);
                at += 3;
            }
        }
    }

    /// <summary>The translations whose patch is in <paramref name="folder"/>, by code, with the file that provides each.</summary>
    public static IReadOnlyDictionary<string, string> Installed(string folder, string? romPath)
    {
        var found = new Dictionary<string, string>(StringComparer.Ordinal);
        if (!Directory.Exists(folder) || romPath is null || RomCheck.Check(romPath).Kind != RomCheck.Kind.Usa) return found;
        byte[] rom;
        try { rom = RomCheck.ReadData(romPath); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return found; }
        foreach (var file in Directory.EnumerateFiles(folder, "*.ips").OrderBy(name => name, StringComparer.OrdinalIgnoreCase))
        {
            try
            {
                if (new FileInfo(file).Length > LanguagePatches.MaximumBytes) continue;
                if (Identify(rom, File.ReadAllBytes(file)) is { } entry) found.TryAdd(entry.Code, Path.GetFileName(file));
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        }
        return found;
    }
}
