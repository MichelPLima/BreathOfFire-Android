using System.Diagnostics;
using System.IO.Compression;

/// <summary>
/// The Play page's title logo, cut from the player's own ROM: the game runs hidden and silent to its title screen
/// (the logo alone on black, before "TM" and "PRESS START" appear), one frame is captured, the black is made
/// transparent and the logo is enlarged 3x with sharp pixels. Nothing of the game's art ships with the launcher.
/// Made once per data folder; a failed attempt is not retried until the ROM changes.
/// </summary>
public static class KeyArt
{
    private static readonly int[] Frames = { 1550, 1650, 1750 };
    private const int Scale = 3;

    public static string LogoPath(string dataRoot) => Path.Combine(dataRoot, GameAdapter.GameId, "art", "logo.png");

    /// <summary>The logo's path when it exists (making it first when it can), else null.</summary>
    public static string? EnsureLogo(string dataRoot, string gameFolder, string rom)
    {
        var logo = LogoPath(dataRoot);
        if (File.Exists(logo)) return logo;
        try
        {
            if (!File.Exists(Path.Combine(gameFolder, GameProcess.ExeName)) || RomCheck.Check(rom).Kind != RomCheck.Kind.Usa) return null;
            var failed = logo + ".failed";
            var stamp = rom + "|" + File.GetLastWriteTimeUtc(rom).Ticks;
            if (File.Exists(failed) && File.ReadAllText(failed) == stamp) return null;
            Directory.CreateDirectory(Path.GetDirectoryName(logo)!);
            if (Make(gameFolder, rom, logo)) return logo;
            File.WriteAllText(failed, stamp);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException or System.ComponentModel.Win32Exception) { }
        return null;
    }

    private static bool Make(string gameFolder, string rom, string logo)
    {
        var work = Path.Combine(Path.GetTempPath(), "bof-companion-art-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(work);
        try
        {
            var script = Path.Combine(work, "title.txt");
            File.WriteAllText(script, $"wait {Frames[^1] + 5}\nquit\n");
            var start = new ProcessStartInfo(Path.Combine(gameFolder, GameProcess.ExeName))
            {
                WorkingDirectory = gameFolder, UseShellExecute = false, CreateNoWindow = true,
                RedirectStandardOutput = true, RedirectStandardError = true,
            };
            foreach (var arg in new[] { "--no-launcher", "--data-dir", Path.Combine(work, "data"), "--rom", rom, "--unpaced", "--script", script })
                start.ArgumentList.Add(arg);
            start.Environment["SDL_VIDEODRIVER"] = "dummy";
            start.Environment["SDL_AUDIODRIVER"] = "dummy";
            start.Environment["BOF_WS"] = "0";
            start.Environment["BOF_WS_SHOT"] = string.Join(",", Frames);
            start.Environment["BOF_WS_SHOT_DIR"] = work;
            using (var process = Process.Start(start)!)
            {
                process.OutputDataReceived += (_, _) => { };
                process.ErrorDataReceived += (_, _) => { };
                process.BeginOutputReadLine();
                process.BeginErrorReadLine();
                if (!process.WaitForExit(30_000)) { try { process.Kill(true); } catch (InvalidOperationException) { } return false; }
            }
            foreach (var shot in Directory.GetFiles(work, "ws-*.ppm").OrderBy(path => path, StringComparer.Ordinal))
            {
                var (width, height, rgb) = ReadPpm(File.ReadAllBytes(shot));
                int left = width, right = -1, top = height, bottom = -1;
                for (var y = 0; y < height; y++)
                    for (var x = 0; x < width; x++)
                    {
                        var i = (y * width + x) * 3;
                        if (rgb[i] + rgb[i + 1] + rgb[i + 2] < 24) continue;
                        left = Math.Min(left, x); right = Math.Max(right, x); top = Math.Min(top, y); bottom = Math.Max(bottom, y);
                    }
                // The logo alone: wide, and ending well above where "PRESS START" appears.
                if (right - left < 150 || bottom - top < 60 || bottom > 140) continue;
                Save(logo, width, rgb, left, right, top, bottom);
                return true;
            }
            return false;
        }
        finally
        {
            try { Directory.Delete(work, true); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }
    }

    private static void Save(string logo, int width, byte[] rgb, int left, int right, int top, int bottom)
    {
            int w = (right - left + 1) * Scale, h = (bottom - top + 1) * Scale;
            var rgba = new byte[w * h * 4];
            for (var y = 0; y < h; y++)
                for (var x = 0; x < w; x++)
                {
                    var i = ((top + y / Scale) * width + left + x / Scale) * 3;
                    var o = (y * w + x) * 4;
                    rgba[o] = rgb[i]; rgba[o + 1] = rgb[i + 1]; rgba[o + 2] = rgb[i + 2];
                    rgba[o + 3] = (byte)(rgb[i] + rgb[i + 1] + rgb[i + 2] < 24 ? 0 : 255);
                }
            var temp = logo + ".tmp";
            File.WriteAllBytes(temp, Png(w, h, rgba));
            File.Move(temp, logo, true);
    }

    private static (int, int, byte[]) ReadPpm(byte[] data)
    {
        var pos = 0;
        string Token()
        {
            while (pos < data.Length && (char.IsWhiteSpace((char)data[pos]) || data[pos] == '#'))
                if (data[pos] == '#') while (pos < data.Length && data[pos] != '\n') pos++; else pos++;
            var begin = pos;
            while (pos < data.Length && !char.IsWhiteSpace((char)data[pos])) pos++;
            return System.Text.Encoding.ASCII.GetString(data, begin, pos - begin);
        }
        if (Token() != "P6") throw new InvalidDataException("not a P6 picture");
        int width = int.Parse(Token()), height = int.Parse(Token());
        if (int.Parse(Token()) != 255) throw new InvalidDataException("not 8-bit");
        pos++;
        if (width <= 0 || height <= 0 || data.Length - pos < width * height * 3) throw new InvalidDataException("short picture");
        return (width, height, data[pos..(pos + width * height * 3)]);
    }

    private static byte[] Png(int width, int height, byte[] rgba)
    {
        using var output = new MemoryStream();
        output.Write(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A });
        var header = new byte[13];
        WriteBig(header, 0, (uint)width); WriteBig(header, 4, (uint)height);
        header[8] = 8; header[9] = 6;   // 8-bit RGBA
        Chunk(output, "IHDR", header);
        using (var raw = new MemoryStream())
        {
            using (var z = new ZLibStream(raw, CompressionLevel.Optimal, true))
                for (var y = 0; y < height; y++) { z.WriteByte(0); z.Write(rgba, y * width * 4, width * 4); }
            Chunk(output, "IDAT", raw.ToArray());
        }
        Chunk(output, "IEND", Array.Empty<byte>());
        return output.ToArray();
    }

    private static void Chunk(Stream output, string type, byte[] body)
    {
        var head = new byte[8];
        WriteBig(head, 0, (uint)body.Length);
        System.Text.Encoding.ASCII.GetBytes(type, 0, 4, head, 4);
        output.Write(head);
        output.Write(body);
        var crcInput = new byte[4 + body.Length];
        Array.Copy(head, 4, crcInput, 0, 4); Array.Copy(body, 0, crcInput, 4, body.Length);
        var crc = new byte[4];
        WriteBig(crc, 0, Crc32(crcInput));
        output.Write(crc);
    }

    private static uint Crc32(byte[] data)
    {
        var crc = 0xFFFFFFFFu;
        foreach (var b in data)
        {
            crc ^= b;
            for (var k = 0; k < 8; k++) crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
        }
        return ~crc;
    }

    private static void WriteBig(byte[] buffer, int at, uint value)
    {
        buffer[at] = (byte)(value >> 24); buffer[at + 1] = (byte)(value >> 16); buffer[at + 2] = (byte)(value >> 8); buffer[at + 3] = (byte)value;
    }
}
