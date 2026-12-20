using System.Diagnostics;
using System.Text;
using System.Text.Json;
using Companion.Launcher.Core;
using Companion.Launcher.Input;
using Companion.Launcher.Languages;
using Companion.Launcher.Music;

// Adapter checks on a temporary game folder with synthetic files only. The ROM, the translation patches and the built
// game are read from where they are (BOF_ROM, BOF_LANGUAGES, BOF_EXE) when given; checks that need them say so when skipped.
var checks = 0;
var skipped = new List<string>();
void Check(bool condition, string name) { if (!condition) throw new Exception("FAIL: " + name); checks++; }

var root = Path.Combine(Path.GetTempPath(), "bof-companion-tests-" + Guid.NewGuid().ToString("N"));
var game = Path.Combine(root, "game");
Directory.CreateDirectory(game);
try
{
    var rom = Environment.GetEnvironmentVariable("BOF_ROM");
    var patches = Environment.GetEnvironmentVariable("BOF_LANGUAGES");
    var exe = Environment.GetEnvironmentVariable("BOF_EXE");
    var haveRom = rom is not null && RomCheck.Check(rom).Kind == RomCheck.Kind.Usa;
    if (!haveRom) skipped.Add("ROM checks (set BOF_ROM to the USA ROM)");

    File.WriteAllBytes(Path.Combine(game, GameProcess.ExeName), Array.Empty<byte>());   // a stand-in: only its name is checked
    File.WriteAllText(Path.Combine(game, "config.ini"),
        "[General]\nAutosave = 0\n\n[Graphics]\n# Window scale\nWindowScale = 3\nFullscreen = 0\n\n[Sound]\nEnableAudio = 1\nVolume = 100\n\n[GamepadMap]\nControls =   DpadUp, DpadDown, DpadLeft, DpadRight, Back, Start, B, A, Y, X, Lb, Rb\n");
    if (haveRom) File.WriteAllText(Path.Combine(game, "rom.cfg"), rom + "\n");

    // Palette packs are listed from the game folder's packs/ when the adapter is built; palettes-*.txt is the game's own listing.
    Directory.CreateDirectory(Path.Combine(game, "packs"));
    File.WriteAllText(Path.Combine(game, "packs", "green_ryu.txt"), "slot 8 D10D6741 - - - - 1AE0 1240 0DA0 - 5C1C 4C10 3008 - - - - -\n");
    File.WriteAllText(Path.Combine(game, "packs", "palettes-4097.txt"), "#slot 0 00000000\n");
    var adapter = new GameAdapter(Path.Combine(root, "data"), game);
    var profile = GameAdapter.Original;

    // ---- settings: defaults read from the game's files; only changed keys are written
    var snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values[NativeConfig.LanguageId].GetString() == "en" && !snapshot.Values[NativeConfig.OriginalMusicId].GetBoolean(), "English and the pack by default");
    Check(snapshot.Values[NativeConfig.RetroAchievementsId].GetBoolean(), "RetroAchievements on by default, as the game");
    Check(snapshot.Values["video.scale"].GetInt32() == 3, "window size read from config.ini");
    var values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    Check(snapshot.Values["stats.enabled"].GetString() == "on" && snapshot.Values["speedrun.timer"].GetString() == "off" && snapshot.Values["access.tts"].GetString() == "off"
        && snapshot.Values["access.tts_rate"].GetString() == "normal" && snapshot.Values["access.tts_voice"].GetString() == "default", "stats on, timer and speech off by default");
    Check(snapshot.Values["input.mouse"].GetString() == "off" && snapshot.Values["input.mouse_pointer"].GetString() == "auto", "mouse off, pointer auto-hide by default");
    Check(snapshot.Values["video.smooth_motion"].GetString() == "off", "smooth motion off by default");
    Check(snapshot.Values["menu.compare"].GetString() == "on" && snapshot.Values["menu.exp_next"].GetString() == "on" && snapshot.Values["menu.spell"].GetString() == "off"
        && snapshot.Values["menu.owned"].GetString() == "off" && snapshot.Values["battle.enemy_hp"].GetString() == "off" && snapshot.Values["speedrun.timer_corner"].GetString() == "top-right"
        && snapshot.Values["access.tts_captions"].GetString() == "off", "menu notes: compare and EXP on, the rest off; enemy HP and captions off; timer top right");
    values["menu.compare"] = OptionValue.From("off");
    values["menu.spell"] = OptionValue.From("on");
    values["battle.enemy_hp"] = OptionValue.From("numbers");
    values["speedrun.timer_corner"] = OptionValue.From("bottom-left");
    values["access.tts_captions"] = OptionValue.From("on");
    values["video.scale"] = OptionValue.From(4);
    values[NativeConfig.LanguageId] = OptionValue.From("fr");
    values["access.tts"] = OptionValue.From("on");
    values["input.mouse"] = OptionValue.From("on");
    values["input.mouse_pointer"] = OptionValue.From("shown");
    values["video.smooth_motion"] = OptionValue.From("on");
    values["speedrun.timer"] = OptionValue.From("both");
    values[NativeConfig.OriginalMusicId] = OptionValue.From(true);
    if (!haveRom) values[GameAdapter.RomId] = OptionValue.From(Path.Combine(root, "missing.sfc"));
    adapter.ApplySettings(profile, values, snapshot.Revision);
    var ini = File.ReadAllText(Path.Combine(game, "config.ini"));
    Check(ini.Contains("WindowScale = 4") && ini.Contains("# Window scale") && ini.Contains("Controls =   DpadUp"), "config.ini: one key changed, comments and pad map kept");
    Check(File.ReadAllText(Path.Combine(game, "language.txt")).Trim() == "fr", "language.txt written");
    Check(File.ReadAllText(Path.Combine(game, "music.txt")).Trim() == "original", "music.txt written");
    Check(File.ReadAllText(Path.Combine(game, "tts.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "timer.txt")).Trim() == "both", "tts.txt and timer.txt written");
    Check(File.ReadAllText(Path.Combine(game, "mouse.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "mouse_pointer.txt")).Trim() == "shown", "mouse.txt and mouse_pointer.txt written");
    Check(File.ReadAllText(Path.Combine(game, "smooth_motion.txt")).Trim() == "on", "smooth_motion.txt written");
    Check(File.ReadAllText(Path.Combine(game, "menu_compare.txt")).Trim() == "off" && File.ReadAllText(Path.Combine(game, "menu_spell.txt")).Trim() == "on"
        && File.ReadAllText(Path.Combine(game, "enemy_hp.txt")).Trim() == "numbers" && File.ReadAllText(Path.Combine(game, "timer_corner.txt")).Trim() == "bottom-left"
        && File.ReadAllText(Path.Combine(game, "tts_captions.txt")).Trim() == "on", "menu, enemy HP, timer corner and caption files written");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["menu.spell"].GetString() == "on" && snapshot.Values["battle.enemy_hp"].GetString() == "numbers", "menu and enemy HP read back");
    Check(snapshot.Values[NativeConfig.LanguageId].GetString() == "fr" && snapshot.Values[NativeConfig.OriginalMusicId].GetBoolean(), "both read back");
    Check(snapshot.Values["video.smooth_motion"].GetString() == "on", "smooth motion read back");

    // ---- palette pack (palette_pack.txt)
    var packOption = adapter.Definition.Options.Single(o => o.Id == NativeConfig.PalettePackId);
    Check(packOption.Choices!.Select(c => c.Value).SequenceEqual(new[] { "off", "green_ryu" }), "palette packs listed from packs/, without palettes-*.txt");
    Check(snapshot.Values[NativeConfig.PalettePackId].GetString() == "off", "no palette pack by default");
    Check(!snapshot.Values.ContainsKey("video.preview_split"), "no before/after split row (the in-game menu previews display rows itself)");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values[NativeConfig.PalettePackId] = OptionValue.From("green_ryu");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    Check(File.ReadAllText(Path.Combine(game, "palette_pack.txt")).Trim() == "green_ryu" && !File.Exists(Path.Combine(game, "preview_split.txt")), "palette_pack.txt written, no preview_split.txt");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values[NativeConfig.PalettePackId].GetString() == "green_ryu", "pack read back");
    File.WriteAllText(Path.Combine(game, "palette_pack.txt"), "gone\n");
    Check(adapter.ReadSettings(profile).Values[NativeConfig.PalettePackId].GetString() == "off", "a pack that is not in packs/ shows Off, as the game plays");
    snapshot = adapter.ReadSettings(profile);

    // ---- colour filter, fast-forward speed (config.ini) and fast-forward music (ff_music.txt)
    Check(snapshot.Values["video.color_filter"].GetString() == "none" && snapshot.Values["video.color_filter_strength"].GetInt32() == 70
        && snapshot.Values["game.turbo_speed"].GetString() == "0" && snapshot.Values["game.ff_music"].GetString() == "normal", "colour filter off, fast-forward max at normal tempo by default");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["video.color_filter"] = OptionValue.From("deuteranopia-sim");
    values["video.color_filter_strength"] = OptionValue.From(40);
    values["game.turbo_speed"] = OptionValue.From("4");
    values["game.ff_music"] = OptionValue.From("mute");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    ini = File.ReadAllText(Path.Combine(game, "config.ini"));
    Check(ini.Contains("ColorFilter=deuteranopia-sim") && ini.Contains("ColorFilterStrength=40") && ini.Contains("TurboSpeed=4"), "config.ini: colour filter and fast-forward speed written");
    Check(File.ReadAllText(Path.Combine(game, "ff_music.txt")).Trim() == "mute", "ff_music.txt written");
    File.WriteAllText(Path.Combine(game, "config.ini"), ini.Replace("ColorFilter=deuteranopia-sim", "ColorFilter = tritan"));
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["video.color_filter"].GetString() == "tritanopia" && snapshot.Values["game.turbo_speed"].GetString() == "4"
        && snapshot.Values["game.ff_music"].GetString() == "mute", "short filter names read as the game reads them; speed and music read back");
    File.WriteAllText(Path.Combine(game, "language.txt"), "de\n");
    Check(adapter.ReadSettings(profile).Values[NativeConfig.LanguageId].GetString() == "en", "an unknown code shows English, as the game plays");

    // ---- randomizer: randomizer.ini [Randomizer], free-text seed, presets; other lines kept
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["rando.enabled"].GetString() == "off" && snapshot.Values["rando.seed"].GetString() == "" && snapshot.Values["rando.preset"].GetString() == "standard", "randomizer off by default");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["rando.enabled"] = OptionValue.From("on");
    values["rando.seed"] = OptionValue.From("  Race night #3\t ");
    values["rando.preset"] = OptionValue.From("custom");
    values["rando.fishing"] = OptionValue.From("on");
    values["rando.shops"] = OptionValue.From("on");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    var randoIni = File.ReadAllText(Path.Combine(game, NativeConfig.RandomizerFile));
    Check(randoIni.Contains("[Randomizer]") && randoIni.Contains("Race night #3") && !randoIni.Contains("\t"), "randomizer.ini written with the seed as the game reads it");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["rando.enabled"].GetString() == "on" && snapshot.Values["rando.seed"].GetString() == "Race night #3"
        && snapshot.Values["rando.preset"].GetString() == "custom" && snapshot.Values["rando.fishing"].GetString() == "on" && snapshot.Values["rando.traps"].GetString() == "on" && snapshot.Values["rando.shops"].GetString() == "on", "randomizer read back");
    // The game writes a new random seed back (Seed= and NewSeed=keep); the launcher shows it and keeps other lines.
    File.WriteAllText(Path.Combine(game, NativeConfig.RandomizerFile), "# mine\n[Randomizer]\nEnabled=on\nSeed=QX7K2M9PAB\nNewSeed=keep\nPreset=everything\n");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["rando.seed"].GetString() == "QX7K2M9PAB" && snapshot.Values["rando.new_seed"].GetString() == "keep" && snapshot.Values["rando.preset"].GetString() == "everything", "a seed the game picked is shown");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["rando.new_seed"] = OptionValue.From("new");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    randoIni = File.ReadAllText(Path.Combine(game, NativeConfig.RandomizerFile));
    Check(randoIni.Contains("# mine") && randoIni.Contains("QX7K2M9PAB") && System.Text.RegularExpressions.Regex.IsMatch(randoIni, @"NewSeed\s*=\s*new"), "new random seed requested, other lines kept");
    Check(NativeConfig.SeedText(new string('a', 80)).Length == 64, "seed capped at 64 characters, as the game");

    // ---- Archipelago: archipelago.ini [Archipelago]; the password goes in encrypted and is never shown again
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["ap.enabled"].GetString() == "off" && snapshot.Values["ap.host"].GetString() == "archipelago.gg" && snapshot.Values["ap.port"].GetString() == "38281"
        && snapshot.Values["ap.slot"].GetString() == "" && snapshot.Values["ap.password"].GetString() == "", "Archipelago off by default, empty slot and password");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["ap.enabled"] = OptionValue.From("on");
    values["ap.host"] = OptionValue.From(" localhost ");
    values["ap.port"] = OptionValue.From("38282");
    values["ap.slot"] = OptionValue.From("Ryu\t1");
    values["ap.password"] = OptionValue.From("launcher-test-pw");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    var apIni = File.ReadAllText(Path.Combine(game, NativeConfig.ArchipelagoFile));
    var stored = System.Text.RegularExpressions.Regex.Match(apIni, @"PasswordProtected\s*=\s*(\S+)").Groups[1].Value;
    Check(apIni.Contains("[Archipelago]") && apIni.Contains("Host=localhost") && apIni.Contains("Port=38282") && apIni.Contains("Slot=Ryu1") && !apIni.Contains("launcher-test-pw")
        && stored.Length > 0 && Dpapi.Unprotect(stored) == "launcher-test-pw", "archipelago.ini written; the password only encrypted");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["ap.enabled"].GetString() == "on" && snapshot.Values["ap.slot"].GetString() == "Ryu1" && snapshot.Values["ap.password"].GetString() == NativeConfig.ApPasswordStored, "Archipelago read back; the password shows only that one is saved");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["ap.port"] = OptionValue.From("not a port");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    apIni = File.ReadAllText(Path.Combine(game, NativeConfig.ArchipelagoFile));
    Check(apIni.Contains("Port=38281") && apIni.Contains("PasswordProtected=" + stored), "a bad port falls back to the default; an unchanged password stays as stored");
    snapshot = adapter.ReadSettings(profile);
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["ap.password"] = OptionValue.From("");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    Check(!File.ReadAllText(Path.Combine(game, NativeConfig.ArchipelagoFile)).Contains(stored), "clearing the row removes the password");

    // ---- keys: hotkeys, save-state slots and the keyboard pad, all by press-a-key rows
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["key.turbo"].GetString() == "Tab" && snapshot.Values["key.save3"].GetString() == "Shift+F3" && snapshot.Values["pad.a"].GetString() == "X", "key defaults without the files");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["key.turbo"] = OptionValue.From("Space");
    values["key.save3"] = OptionValue.From("Ctrl+3");
    values["pad.a"] = OptionValue.From("Return");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    ini = File.ReadAllText(Path.Combine(game, "config.ini"));
    ini = ini.Replace(" = ", "="); Check(ini.Contains("Turbo=Space") && ini.Contains("Save=Shift+F1,Shift+F2,Ctrl+3,Shift+F4"), "hotkey and slot list written to [KeyMap]");
    var pad = File.ReadAllText(Path.Combine(game, NativeConfig.KeybindsFile));
    pad = pad.Replace(" = ", "="); Check(pad.Contains("[player1]") && pad.Contains("a=Return") && pad.Contains("select=Right Shift"), "keybinds.ini written with every pad key");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["key.turbo"].GetString() == "Space" && snapshot.Values["key.save3"].GetString() == "Ctrl+3" && snapshot.Values["pad.a"].GetString() == "Return", "keys read back");

    // ---- inventory and bug-fix rows: one word file each, original by default
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["items.full_bag"].GetString() == "off" && snapshot.Values["fix.nina_exp"].GetString() == "original" && snapshot.Values["fix.damage_overflow"].GetString() == "off"
        && snapshot.Values["items.auto_sort"].GetString() == "off" && snapshot.Values["menu.equip"].GetString() == "on" && snapshot.Values["menu.acc_help"].GetString() == "on", "inventory and fix rows default to the original; equip compare on");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["items.full_bag"] = OptionValue.From("on");
    values["fix.nina_exp"] = OptionValue.From("smooth");
    values["fix.damage_overflow"] = OptionValue.From("on");
    values["items.auto_sort"] = OptionValue.From("on");
    values["menu.equip"] = OptionValue.From("off");
    values["menu.acc_help"] = OptionValue.From("off");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    Check(File.ReadAllText(Path.Combine(game, "bag_sort.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "menu_equip.txt")).Trim() == "off", "bag_sort.txt and menu_equip.txt written");
    Check(File.ReadAllText(Path.Combine(game, "menu_acchelp.txt")).Trim() == "off", "menu_acchelp.txt written");
    Check(File.ReadAllText(Path.Combine(game, "full_bag.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "nina_exp.txt")).Trim() == "smooth" && File.ReadAllText(Path.Combine(game, "fix_damage_overflow.txt")).Trim() == "on", "the words the game reads are written");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["items.full_bag"].GetString() == "on" && snapshot.Values["fix.nina_exp"].GetString() == "smooth"
        && snapshot.Values["items.auto_sort"].GetString() == "on" && snapshot.Values["menu.equip"].GetString() == "off", "inventory, sort, equip and fix rows read back");

    // ---- gameplay switches (src/bof_defx.c): one word file each, original by default
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["play.shared_exp"].GetString() == "off" && snapshot.Values["play.uncap"].GetString() == "off" && snapshot.Values["play.party_rotate"].GetString() == "off", "gameplay switches default to the original");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["play.shared_exp"] = OptionValue.From("on");
    values["play.uncap"] = OptionValue.From("on");
    values["play.party_rotate"] = OptionValue.From("on");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    Check(File.ReadAllText(Path.Combine(game, "shared_exp.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "uncap.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "party_rotate.txt")).Trim() == "on", "the gameplay words the game reads are written");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["play.shared_exp"].GetString() == "on" && snapshot.Values["play.uncap"].GetString() == "on" && snapshot.Values["play.party_rotate"].GetString() == "on", "gameplay switches read back");

    // ---- Definitive Edition switches (src/bof_definitive.c) and the new choices of shared EXP and party rotate
    Check(snapshot.Values["play.de_field"].GetString() == "off" && snapshot.Values["play.de_fusion"].GetString() == "original" && snapshot.Values["play.de_ngplus"].GetString() == "off" && snapshot.Values["play.de_balance"].GetString() == "off", "Definitive switches default to the original");
    values = snapshot.Values.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
    values["play.shared_exp"] = OptionValue.From("pool");
    values["play.party_rotate"] = OptionValue.From("lr");
    values["play.de_field"] = OptionValue.From("on");
    values["play.de_fusion"] = OptionValue.From("definitive");
    values["play.de_ngplus"] = OptionValue.From("on");
    values["play.de_balance"] = OptionValue.From("on");
    adapter.ApplySettings(profile, values, snapshot.Revision);
    Check(File.ReadAllText(Path.Combine(game, "shared_exp.txt")).Trim() == "pool" && File.ReadAllText(Path.Combine(game, "party_rotate.txt")).Trim() == "lr", "pool and L and R written");
    Check(File.ReadAllText(Path.Combine(game, "de_field.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "de_fusion.txt")).Trim() == "definitive" && File.ReadAllText(Path.Combine(game, "de_ngplus.txt")).Trim() == "on" && File.ReadAllText(Path.Combine(game, "de_balance.txt")).Trim() == "on", "Definitive words written");
    snapshot = adapter.ReadSettings(profile);
    Check(snapshot.Values["play.shared_exp"].GetString() == "pool" && snapshot.Values["play.party_rotate"].GetString() == "lr" && snapshot.Values["play.de_field"].GetString() == "on"
        && snapshot.Values["play.de_fusion"].GetString() == "definitive" && snapshot.Values["play.de_ngplus"].GetString() == "on" && snapshot.Values["play.de_balance"].GetString() == "on", "Definitive switches read back");

    // ---- RetroAchievements: blocked by a translation only
    Check(adapter.BlockedReason(profile, new Dictionary<string, JsonElement> { [NativeConfig.LanguageId] = OptionValue.From("fr") })!.Contains("Français"), "translation blocks achievements, by name");
    Check(adapter.BlockedReason(profile, new Dictionary<string, JsonElement> { [NativeConfig.LanguageId] = OptionValue.From("en") }) is null, "English keeps achievements");
    Check(adapter.CredentialStore(profile) is not null, "token store beside the game");
    if (haveRom)
    {
        var reference = adapter.GameFor(profile, adapter.ReadSettings(profile).Values)!;
        Check(reference.GameId == 449 && reference.Hash == RomCheck.Md5, "game 449 with the USA hash");
        var plan = adapter.BuildLaunchPlan(profile, adapter.ReadSettings(profile).Values, false);
        Check(plan.Arguments.SequenceEqual(new[] { "--no-launcher", "--rom", rom! }) && plan.WorkingDirectory == game, "launch: the game with --rom, in its folder");
    }

    // ---- languages
    var junk = Path.Combine(root, "junk.ips");
    File.WriteAllBytes(junk, Encoding.ASCII.GetBytes("PATCH").Concat(new byte[] { 0, 0, 0x10, 0, 1, 0xAA }).Concat(Encoding.ASCII.GetBytes("EOF")).ToArray());
    Check(Translations.ApplyIps(new byte[16], File.ReadAllBytes(junk))[0x10] == 0xAA, "IPS record past the end grows the image");
    Check(Translations.ApplyIps(new byte[4], Encoding.ASCII.GetBytes("PATCH").Concat(new byte[] { 0, 0, 1, 0, 0, 0, 2, 7 }).Concat(Encoding.ASCII.GetBytes("EOF")).ToArray()).SequenceEqual(new byte[] { 0, 7, 7, 0 }), "IPS RLE record");
    try { Translations.ApplyIps(new byte[4], Encoding.ASCII.GetBytes("NOTAPATCH")); Check(false, "non-IPS refused"); }
    catch (InvalidDataException) { checks++; }
    var languages = adapter.Languages(profile);
    Check(languages.Count == 6 && languages[0].Ready && languages.Skip(1).All(l => !l.Ready && !l.KeepsAchievements), "English ready; five translations need patches and turn achievements off");
    if (haveRom)
    {
        try { LanguagePatches.Add(adapter, profile, junk); Check(false, "junk patch refused"); }
        catch (InvalidDataException error) { Check(error.Message.Contains("does not make any translation"), "junk patch refused with the reason"); }
        if (patches is not null && Directory.Exists(patches))
        {
            var codes = new List<string>();
            foreach (var file in Directory.EnumerateFiles(patches, "*.ips").OrderBy(f => f))
                codes.Add(LanguagePatches.Add(adapter, profile, file).Code);
            Check(codes.OrderBy(c => c).SequenceEqual(new[] { "es", "fr", "it", "it-b", "pt-BR" }), "the five patches identified: " + string.Join(",", codes));
            Check(adapter.Languages(profile).All(l => l.Ready), "all six ready once their patches are in");
            Check(!adapter.CheckReady(profile, adapter.ReadSettings(profile).Values).Summary.Contains("needs its patch"), "no missing-patch note");
        }
        else skipped.Add("patch identification (set BOF_LANGUAGES to the folder holding the five .ips)");
    }

    // ---- music: import a pack of silent tracks under foreign names
    var pack = Path.Combine(root, "pack");
    Directory.CreateDirectory(pack);
    byte[] Silent() { var t = new byte[8 + 44100 * 4]; "MSU1"u8.CopyTo(t); return t; }
    File.WriteAllBytes(Path.Combine(pack, "16 - Starting the Journey.pcm"), Silent());
    File.WriteAllBytes(Path.Combine(pack, "track19.pcm"), Silent());
    File.WriteAllBytes(Path.Combine(pack, "bof_msu-38.pcm"), Silent());
    File.WriteAllBytes(Path.Combine(pack, "bof_msu-99.pcm"), Silent());
    File.WriteAllText(Path.Combine(pack, "readme.txt"), "made up");
    var status = await MusicPackImporter.ImportAsync(adapter, profile, pack, null, CancellationToken.None);
    var music = adapter.MusicDirectory(profile);
    Check(status.Found.SequenceEqual(new[] { 16, 19, 38 }) && File.Exists(Path.Combine(music, "bof-16.pcm")) && File.Exists(Path.Combine(music, "bof-38.pcm")), "tracks found by number and named for the game: " + string.Join(",", status.Found) + " ignored " + string.Join("; ", status.Ignored));
    Check(status.Missing.Count == 49 && status.Ignored.Count == 2, "49 missing; the unknown track and the readme ignored");
    Check(status.Summary(adapter.Tracks.Count).Contains("3 of 52"), "summary counts the game's 52 tracks: " + status.Summary(adapter.Tracks.Count));

    if (exe is not null && File.Exists(exe) && haveRom)
    {
        // The game, started on this folder as its data folder, finds exactly the tracks the launcher wrote.
        File.WriteAllText(Path.Combine(game, "music.txt"), "pack\n");
        File.WriteAllText(Path.Combine(game, "language.txt"), "en\n");
        var start = new ProcessStartInfo(exe) { RedirectStandardError = true, RedirectStandardOutput = true, UseShellExecute = false };
        foreach (var a in new[] { "--no-launcher", "--rom", rom!, "--data-dir", game, "--unpaced", "--exit-at-frame", "120" }) start.ArgumentList.Add(a);
        start.Environment["SDL_AUDIODRIVER"] = "dummy"; start.Environment["SDL_VIDEODRIVER"] = "dummy";
        start.Environment.Remove("SNESRECOMP_MSU1");
        using var process = Process.Start(start)!;
        var stdout = process.StandardOutput.ReadToEndAsync();
        var stderr = await process.StandardError.ReadToEndAsync();
        if (!process.WaitForExit(120_000)) { process.Kill(true); throw new Exception("FAIL: the game did not finish 120 frames"); }
        var line = (stderr + await stdout).Split('\n').FirstOrDefault(l => l.StartsWith("[music]"))?.Trim() ?? "(no [music] line)";
        Check(line.StartsWith("[music] Music pack: 3 of 52 tracks"), "the game finds the imported tracks: " + line);
    }
    else skipped.Add("game round trip (set BOF_EXE to the built game and BOF_ROM)");

    // ---- UI sounds from the ROM: the game folder's stand-in exe cannot make them, so none, and a stamp stops retries
    if (haveRom)
    {
        Check(UiSoundsArt.Ensure(Path.Combine(root, "data"), game, rom!) is null, "no UI sounds from a stand-in exe");
        Check(File.Exists(Path.Combine(UiSoundsArt.Folder(Path.Combine(root, "data")), ".failed")), "a failed attempt is stamped");
    }
    if (exe is not null && File.Exists(exe) && haveRom)
    {
        var sfxData = Path.Combine(root, "sfx-data");
        var sounds = UiSoundsArt.Ensure(sfxData, Path.GetDirectoryName(Path.GetFullPath(exe))!, rom!);
        Check(sounds is not null, "UI sounds made from the ROM");
        foreach (var file in new[] { sounds!.Move!, sounds.Accept!, sounds.Back! })
        {
            var wav = File.ReadAllBytes(file);
            Check(wav.Length > 44 + 4 * 2000 && System.Text.Encoding.ASCII.GetString(wav, 0, 4) == "RIFF" && BitConverter.ToInt32(wav, 24) == 44100
                  && BitConverter.ToInt16(wav, 22) == 2 && BitConverter.ToInt16(wav, 34) == 16, "a 16-bit stereo 44.1 kHz WAV: " + Path.GetFileName(file));
        }
        Check(UiSoundsArt.Ensure(sfxData, game, rom!) is not null, "made once: found again without running the game");
    }
    else skipped.Add("UI sounds from the ROM (set BOF_EXE and BOF_ROM)");

    MusicPackImporter.Remove(adapter, profile);
    Check(!Directory.Exists(music), "remove deletes the music folder");

    // ---- controllers: written into config.ini [GamepadMap]
    var configuration = adapter.ImportExisting(profile)!;
    Check(configuration.DefaultProfile.BindingsFor("snes.a")[0].Control == PhysicalControl.East, "pad map read from config.ini (B is SNES A)");
    adapter.ExportToRuntime(profile, configuration);
    ini = File.ReadAllText(Path.Combine(game, "config.ini"));
    Check(ini.Contains("[Controller]") && ini.Contains("DeadzoneP1") && ini.Contains("WindowScale = 4"), "controller export keeps the rest of config.ini");

    // ---- saves
    Check(adapter.SaveSources(profile).Single() == Path.Combine(game, "saves"), "saves\\ (with each translation's saves\\<code>\\)");

    // ---- jukebox (launcher 0.13.0): the game's own --jukebox stdin mode, played through the pipe
    var jukebox = (IJukeboxGame)adapter;
    Check(jukebox.JukeboxTracks.Count == MusicTracks.All.Count && jukebox.JukeboxTracks.All(t => t.Number is >= 16 and <= 68), "jukebox offers the game's songs 16-68");
    Check(jukebox.JukeboxProcess(profile) is null == (jukebox.JukeboxUnavailableReason(profile) is not null), "jukebox: a process exactly when there is no reason not to");
    if (!haveRom) Check(jukebox.JukeboxProcess(profile) is null && jukebox.JukeboxUnavailableReason(profile)!.Contains("ROM"), "jukebox waits for the ROM");
    if (exe is not null && haveRom)
    {
        var start = jukebox.JukeboxProcess(profile);
        Check(start is not null && start.ArgumentList.Contains("--jukebox") && start.Environment["SDL_AUDIODRIVER"] == "dummy", "jukebox process once the ROM checks out");
        (int Code, byte[] Pcm, List<string> Err) Run(IEnumerable<string> args, string input, Func<List<string>, bool>? quitWhen = null)
        {
            var info = new ProcessStartInfo(exe) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true };
            foreach (var arg in args) info.ArgumentList.Add(arg);
            info.Environment["SDL_VIDEODRIVER"] = "dummy"; info.Environment["SDL_AUDIODRIVER"] = "dummy";
            using var process = Process.Start(info)!;
            var err = new List<string>();
            process.ErrorDataReceived += (_, e) => { if (e.Data is not null) lock (err) err.Add(e.Data); };
            process.BeginErrorReadLine();
            var pcm = new MemoryStream();
            var reader = Task.Run(() => process.StandardOutput.BaseStream.CopyTo(pcm));
            process.StandardInput.Write(input); process.StandardInput.Flush();
            var until = DateTime.UtcNow.AddSeconds(120);
            while (!process.HasExited && DateTime.UtcNow < until)
            {
                lock (err) if (quitWhen?.Invoke(err) == true) { try { process.StandardInput.WriteLine("quit"); process.StandardInput.Close(); } catch (IOException) { } quitWhen = null; }
                Thread.Sleep(20);
            }
            if (!process.WaitForExit(10_000)) { process.Kill(true); throw new Exception("FAIL: jukebox process did not end"); }
            reader.Wait(10_000);
            process.WaitForExit();
            lock (err) return (process.ExitCode, pcm.ToArray(), err.ToList());
        }
        static bool Loud(byte[] pcm) { for (var i = 0; i + 1 < pcm.Length; i += 2) if (Math.Abs(BitConverter.ToInt16(pcm, i)) > 256) return true; return false; }

        var jingle = Run(new[] { "--jukebox", "--rom", rom! }, "rate 48000\nplay 30\n");
        Check(jingle.Code == 0 && jingle.Err.Contains("{\"ended\":30}") && jingle.Pcm.Length % 4 == 0 && Loud(jingle.Pcm), "jukebox: a jingle plays, sends ended, exits 0");
        var song = Run(new[] { "--jukebox", "--rom", rom! }, "rate 32000\nplay 16\n", err => err.Contains("{\"loop\":16,\"n\":1}"));
        Check(song.Code == 0 && song.Err.Contains("{\"loop\":16,\"n\":1}") && Loud(song.Pcm) && song.Pcm.Length > 4 * 32000 * 10, "jukebox: a song loops (loop event), quit ends it with 0");
        var missing = Run(new[] { "--jukebox", "--rom", Path.Combine(root, "no-such.sfc") }, "rate 32000\nplay 16\n");
        Check(missing.Code == 2 && missing.Err.LastOrDefault()?.Contains("No ROM") == true, "jukebox refuses without a ROM: exit 2, reason last");
        var other = Path.Combine(root, "other.sfc"); File.WriteAllBytes(other, new byte[RomCheck.Size]);
        var wrong = Run(new[] { "--jukebox", "--rom", other }, "rate 32000\nplay 16\n");
        Check(wrong.Code == 2 && wrong.Err.LastOrDefault()?.Contains("not the Breath of Fire (USA) ROM") == true, "jukebox refuses another ROM: exit 2, reason last");
    }
    else skipped.Add("jukebox pipe (set BOF_EXE and BOF_ROM)");

    // ---- updates (launcher 0.13.0): player files the package did not ship follow the player, with no hook of ours
    {
        var parent = Path.Combine(root, "Games", "Breath of Fire");
        var old = Path.Combine(parent, "v0.2.2");
        Directory.CreateDirectory(Path.Combine(old, "diagnostics"));
        Directory.CreateDirectory(Path.Combine(old, "saves"));
        File.WriteAllText(Path.Combine(old, "diagnostics", "on.txt"), "on\n");
        File.WriteAllText(Path.Combine(old, "config.ini"), "[Graphics]\nWindowScale = 4\n");
        File.WriteAllText(Path.Combine(old, "text_speed.txt"), "instant\n");
        File.WriteAllBytes(Path.Combine(old, "saves", "bof.srm"), new byte[] { 1, 2, 3 });
        File.WriteAllText(Path.Combine(old, "config.default.ini"), "old default\n");
        File.WriteAllText(Path.Combine(old, "old-only.dll"), "old program file");
        File.WriteAllText(Path.Combine(old, "Breath of Fire Companion.exe"), "old launcher");
        File.WriteAllText(Path.Combine(old, GameProcess.ExeName), "old game");
        var zip = Path.Combine(root, "breathoffire-0.3.0-windows-x64.zip");
        using (var archive = System.IO.Compression.ZipFile.Open(zip, System.IO.Compression.ZipArchiveMode.Create))
            foreach (var (name, text) in new[] { ("Breath of Fire Companion.exe", "new launcher"), (GameProcess.ExeName, "new game"), ("config.default.ini", "new default\n") })
                using (var writer = new StreamWriter(archive.CreateEntry("breathoffire-0.3.0/" + name).Open())) writer.Write(text);
        var release = new Companion.Launcher.Updates.UpdateRelease(Companion.Launcher.Updates.SemanticVersion.Parse("0.3.0"), "v0.3.0", "0.3.0", "",
            new Companion.Launcher.Updates.UpdateAsset(Path.GetFileName(zip), new Uri(zip), new FileInfo(zip).Length, null), null, null, false);
        var work = Path.Combine(parent, ".companion-update-test");
        Directory.CreateDirectory(work);
        var result = Companion.Launcher.Updates.UpdateInstaller.Install(new InstallAt(adapter, old, "0.2.2", Path.Combine(root, "data", "upd")), release, zip, work,
            new Companion.Launcher.Updates.UpdateInstallOptions { ShortcutDirectories = Array.Empty<string>() });
        var next = result.NewDirectory;
        Check(Path.GetFileName(next) == "v0.3.0" && Directory.Exists(old), "update installs beside the old version (kept for rollback)");
        Check(File.ReadAllText(Path.Combine(next, "diagnostics", "on.txt")) == "on\n", "update carries diagnostics\\on.txt");
        Check(File.Exists(Path.Combine(next, "config.ini")) && File.Exists(Path.Combine(next, "text_speed.txt")) && File.ReadAllBytes(Path.Combine(next, "saves", "bof.srm")).Length == 3,
            "update carries config.ini, option files and saves\\");
        Check(File.ReadAllText(Path.Combine(next, "config.default.ini")) == "new default\n" && File.ReadAllText(Path.Combine(next, GameProcess.ExeName)) == "new game", "files the release ships stay as shipped");
        Check(!File.Exists(Path.Combine(next, "old-only.dll")), "a hand-unzipped install's program files stay behind");
    }

    Console.WriteLine(JsonSerializer.Serialize(new { passed = true, checks, skipped }));
    return 0;
}
finally
{
    try { Directory.Delete(root, true); } catch (IOException) { }
}
/// <summary>The adapter's own update hooks, installed from a test folder instead of the running launcher's.</summary>
sealed class InstallAt(Companion.Launcher.Updates.IUpdatableGame game, string install, string version, string data) : Companion.Launcher.Updates.IUpdatableGame
{
    public Companion.Launcher.Updates.UpdateSource UpdateSource => game.UpdateSource;
    public string UpdateDataDirectory => data;
    public string? CurrentVersion => version;
    public string InstallDirectory => install;
    public void MigrateInstall(Companion.Launcher.Updates.UpdateMigrationContext context) => game.MigrateInstall(context);
    public bool CarryPlayerFiles => game.CarryPlayerFiles;
}
