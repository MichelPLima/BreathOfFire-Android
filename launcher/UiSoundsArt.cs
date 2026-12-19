using Companion.Launcher.Core;
using System.Diagnostics;

/// <summary>
/// The launcher's cursor, confirm and cancel sounds, made from the player's own ROM: the game's sound driver plays its
/// menu sounds ($01 move, $02 accept, $03 back) on a private sound chip and writes them as WAVs
/// (BreathOfFire.exe --render-ui-sounds, see docs/JUKEBOX.md). Nothing of the game's audio ships with the launcher.
/// Made once per data folder; a failed attempt is not retried until the ROM changes. Without them the kit's own sounds play.
/// </summary>
public static class UiSoundsArt
{
    private static readonly string[] Names = { "move.wav", "accept.wav", "back.wav" };

    public static string Folder(string dataRoot) => Path.Combine(dataRoot, GameAdapter.GameId, "sfx");

    /// <summary>The three sounds (making them first when it can), else null.</summary>
    public static UiSoundFiles? Ensure(string dataRoot, string gameFolder, string rom)
    {
        var folder = Folder(dataRoot);
        UiSoundFiles Files() => new()
        {
            Move = Path.Combine(folder, Names[0]), Accept = Path.Combine(folder, Names[1]), Back = Path.Combine(folder, Names[2]),
        };
        if (Names.All(name => File.Exists(Path.Combine(folder, name)))) return Files();
        try
        {
            if (!File.Exists(Path.Combine(gameFolder, GameProcess.ExeName)) || RomCheck.Check(rom).Kind != RomCheck.Kind.Usa) return null;
            var failed = Path.Combine(folder, ".failed");
            var stamp = rom + "|" + File.GetLastWriteTimeUtc(rom).Ticks;
            if (File.Exists(failed) && File.ReadAllText(failed) == stamp) return null;
            Directory.CreateDirectory(folder);
            if (Make(gameFolder, rom, folder) && Names.All(name => File.Exists(Path.Combine(folder, name)))) return Files();
            File.WriteAllText(failed, stamp);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.ComponentModel.Win32Exception) { }
        return null;
    }

    private static bool Make(string gameFolder, string rom, string folder)
    {
        var start = new ProcessStartInfo(Path.Combine(gameFolder, GameProcess.ExeName))
        {
            WorkingDirectory = gameFolder, UseShellExecute = false, CreateNoWindow = true,
            RedirectStandardOutput = true, RedirectStandardError = true,
        };
        foreach (var arg in new[] { "--render-ui-sounds", folder, "--rom", rom })
            start.ArgumentList.Add(arg);
        start.Environment["SDL_VIDEODRIVER"] = "dummy";
        start.Environment["SDL_AUDIODRIVER"] = "dummy";
        Process process;
        try { process = Process.Start(start)!; }
        catch (System.ComponentModel.Win32Exception) { return false; }   // not a program this machine can run: a failed attempt
        using var _ = process;
        process.OutputDataReceived += (_, _) => { };
        process.ErrorDataReceived += (_, _) => { };
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        if (!process.WaitForExit(15_000)) { try { process.Kill(true); } catch (InvalidOperationException) { } return false; }
        return process.ExitCode == 0;
    }
}
