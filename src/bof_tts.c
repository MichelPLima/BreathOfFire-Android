/* Read dialogue aloud (M21, accessibility). Off by default.
 *
 * The text engine (docs/research/design-overlay.md §5): every character drawn passes $80:BA6E with its code in A
 * (main text, dictionary words, and names and numbers from the variable buffer), whatever the text speed; control
 * codes below $0E dispatch at $80:BA48 with X = code * 2: 02 new line, 04 wait for a button (end of a page), 01
 * end of the message. The hooks copy each page into a host buffer and never change the game. When a page is
 * complete (04 or 01) its plain text goes to a worker thread, which owns SAPI and speaks it, cutting off the page
 * before; the game thread never waits on speech.
 *
 * Characters (USA): $7F space, $81-$9A a-z, $C1-$DA A-Z, ASCII digits and punctuation, except that the font draws
 * '>' as '!', '<' as '.', ')' as an apostrophe, the apostrophe as ':' and '%' as ',' (checked against frames of
 * the prologue: "Wake up warrior>" is drawn "Wake up warrior!"). A translation uses the same letter codes; its accented letters are not mapped yet and are
 * left out (each unknown code is logged once).
 *
 * Options (files beside the game, like the other options; in-game rows too): tts.txt on/off, tts_rate.txt
 * slow/normal/fast/fastest, tts_voice.txt a SAPI voice token name or "default".
 * Tests: BOF_TTS=on turns it on; BOF_TTS_LOG=<file> writes each page as a line; BOF_TTS_WAV=<file> sends the voice
 * to a WAV file instead of the speakers. Without BOF_TTS_WAV a log-only run creates no voice at all. */
#include "bof_tts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "host_paths.h"
#include "snes_settings_menu.h"
#include "desktop/host_api.h"
#include "snes_overlay_draw.h"
#include "bof_hud.h"

#ifdef _WIN32
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <sapi.h>
#endif

enum { kGlyphHook = 0x80BA6Eu, kCodeHook = 0x80BA48u, kLineCap = 1024, kQueue = 32, kMaxVoices = 12 };

static const char *const kRateNames[] = { "slow", "normal", "fast", "fastest" };
static const char *const kRateText[] = { "SLOW", "NORMAL", "FAST", "FASTEST" };
static const int kRateValue[] = { -3, 0, 3, 6 };
static const char *const kOnOff[] = { "off", "on" };
static const char *const kOnOffText[] = { "OFF", "ON" };

static int s_on, s_captions, s_rate = 1, s_voice;
static char s_caption[kLineCap];
static int s_caption_frame = -1;   /* s_voice: 0 = default, else index + 1 into s_voice_ids */
static char s_voice_ids[kMaxVoices][96];
static char s_voice_labels[kMaxVoices + 1][40];
static const char *s_voice_choices[kMaxVoices + 1];
static int s_voice_count;
static char s_line[kLineCap];
static int s_len;
static unsigned char s_unknown_logged[256];

/* ---------------------------------------------------------------- character map */

static int map_char(unsigned c)
{
    if (c == 0x7F) return ' ';
    if (c >= 0x81 && c <= 0x9A) return 'a' + (int)(c - 0x81);
    if (c >= 0xC1 && c <= 0xDA) return 'A' + (int)(c - 0xC1);
    switch (c) {
    case '>': return '!';
    case '<': return '.';
    case ')': return '\'';
    case '\'': return ':';   /* speaker labels: "Sara' No..." is drawn "Sara: No..." */
    case '%': return ',';
    default: break;
    }
    if (c >= 0x20 && c < 0x7F) return (int)c;
    return -1;
}

static void put(int ch)
{
    if (ch == ' ' && (s_len == 0 || s_line[s_len - 1] == ' ')) return;
    if (s_len < kLineCap - 1) s_line[s_len++] = (char)ch;
}

/* ---------------------------------------------------------------- worker */

#ifdef _WIN32
/* SPDFID_WaveFormatEx ({C31ADBAE-527F-4ff5-A230-F62BB61FF70C}, SpeechAudioFormatGUIDWave in sapi.h): declared by
 * sapi.h but not in sapi.lib for this toolchain. */
static const GUID kWaveFormatExId = { 0xC31ADBAE, 0x527F, 0x4FF5, { 0xA2, 0x30, 0xF6, 0x2B, 0xB6, 0x1F, 0xF7, 0x0C } };

static CRITICAL_SECTION s_lock;
static HANDLE s_wake, s_thread;
static char s_queue[kQueue][kLineCap];
static int s_head, s_tail;
static volatile LONG s_quit, s_settings_gen;
static char s_log_path[1024], s_wav_path[1024];

static void apply_voice(ISpVoice *v)
{
    if (s_voice <= 0 || s_voice > s_voice_count) { ISpVoice_SetVoice(v, NULL); return; }
    WCHAR id[256];
    char full[256];
    snprintf(full, sizeof full, "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices\\Tokens\\%s", s_voice_ids[s_voice - 1]);
    MultiByteToWideChar(CP_UTF8, 0, full, -1, id, 256);
    ISpObjectToken *token = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_SpObjectToken, NULL, CLSCTX_ALL, &IID_ISpObjectToken, (void **)&token))) {
        if (SUCCEEDED(ISpObjectToken_SetId(token, NULL, id, FALSE))) ISpVoice_SetVoice(v, token);
        ISpObjectToken_Release(token);
    }
}

static DWORD WINAPI worker(LPVOID arg)
{
    (void)arg;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ISpVoice *voice = NULL;
    ISpStream *stream = NULL;
    const int to_wav = s_wav_path[0] != 0, log_only = s_log_path[0] && !to_wav;
    if (!log_only && SUCCEEDED(CoCreateInstance(&CLSID_SpVoice, NULL, CLSCTX_ALL, &IID_ISpVoice, (void **)&voice)) && to_wav) {
        WAVEFORMATEX wfx = { WAVE_FORMAT_PCM, 1, 22050, 44100, 2, 16, 0 };
        WCHAR wpath[1024];
        MultiByteToWideChar(CP_UTF8, 0, s_wav_path, -1, wpath, 1024);
        if (SUCCEEDED(CoCreateInstance(&CLSID_SpStream, NULL, CLSCTX_ALL, &IID_ISpStream, (void **)&stream)) &&
            SUCCEEDED(ISpStream_BindToFile(stream, wpath, SPFM_CREATE_ALWAYS, &kWaveFormatExId, &wfx, 0)))
            ISpVoice_SetOutput(voice, (IUnknown *)stream, TRUE);
        else {
            fprintf(stderr, "[tts] cannot open %s for the voice; not speaking\n", s_wav_path);
            if (stream) { ISpStream_Release(stream); stream = NULL; }
            ISpVoice_Release(voice); voice = NULL;
        }
    }
    if (!log_only && !voice) fprintf(stderr, "[tts] no SAPI voice; dialogue is not read aloud\n");
    LONG gen = -1;
    char page[kLineCap];
    while (!s_quit) {
        WaitForSingleObject(s_wake, INFINITE);
        for (;;) {
            EnterCriticalSection(&s_lock);
            const int have = s_head != s_tail;
            if (have) { memcpy(page, s_queue[s_tail], kLineCap); s_tail = (s_tail + 1) % kQueue; }
            LeaveCriticalSection(&s_lock);
            if (!have) break;
            if (s_log_path[0]) {
                FILE *f = fopen(s_log_path, "ab");
                if (f) { fprintf(f, "%s\n", page); fclose(f); }
            }
            if (!voice) continue;
            if (gen != s_settings_gen) { gen = s_settings_gen; ISpVoice_SetRate(voice, kRateValue[s_rate]); apply_voice(voice); }
            WCHAR w[kLineCap];
            MultiByteToWideChar(CP_UTF8, 0, page, -1, w, kLineCap);
            /* WAV: every page in full, one after another. Speakers: the newest page cuts off the one before. */
            ISpVoice_Speak(voice, w, to_wav ? SPF_IS_NOT_XML : SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, NULL);
        }
    }
    if (voice) {
        if (!to_wav) ISpVoice_Speak(voice, L"", SPF_ASYNC | SPF_PURGEBEFORESPEAK, NULL);
        ISpVoice_Release(voice);
    }
    if (stream) { ISpStream_Close(stream); ISpStream_Release(stream); }
    CoUninitialize();
    return 0;
}

static void start_worker(void)
{
    if (s_thread) return;
    InitializeCriticalSection(&s_lock);
    s_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    s_thread = CreateThread(NULL, 0, worker, NULL, 0, NULL);
}

static void enqueue(const char *text)
{
    if (!s_thread) start_worker();
    EnterCriticalSection(&s_lock);
    snprintf(s_queue[s_head], kLineCap, "%s", text);
    s_head = (s_head + 1) % kQueue;
    if (s_head == s_tail) s_tail = (s_tail + 1) % kQueue;   /* full: drop the oldest */
    LeaveCriticalSection(&s_lock);
    SetEvent(s_wake);
}

static void enumerate_voices(void)
{
    HKEY key;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Speech\\Voices\\Tokens", 0, KEY_READ, &key) != ERROR_SUCCESS) return;
    for (DWORD i = 0; s_voice_count < kMaxVoices; i++) {
        char name[96];
        DWORD n = sizeof name;
        if (RegEnumKeyExA(key, i, name, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        char desc[128] = "";
        DWORD dn = sizeof desc;
        RegGetValueA(key, name, NULL, RRF_RT_REG_SZ, NULL, desc, &dn);
        snprintf(s_voice_ids[s_voice_count], sizeof s_voice_ids[0], "%s", name);
        /* "Microsoft Zira Desktop - English (United States)" -> "ZIRA DESKTOP" */
        const char *d = desc[0] ? desc : name;
        if (!strncmp(d, "Microsoft ", 10)) d += 10;
        char *label = s_voice_labels[s_voice_count + 1];
        size_t k = 0;
        for (; d[k] && k < sizeof s_voice_labels[0] - 1 && strncmp(d + k, " - ", 3); k++)
            label[k] = (char)(d[k] >= 'a' && d[k] <= 'z' ? d[k] - 32 : d[k]);
        label[k] = 0;
        s_voice_count++;
    }
    RegCloseKey(key);
}
#else
static void enqueue(const char *text) { (void)text; }
static void enumerate_voices(void) {}
#endif

/* ---------------------------------------------------------------- hooks */

static void flush_page(void)
{
    while (s_len && s_line[s_len - 1] == ' ') s_len--;
    s_line[s_len] = 0;
    if (s_len && s_on) enqueue(s_line);
    if (s_len && s_captions) { memcpy(s_caption, s_line, (size_t)s_len + 1); s_caption_frame = snes_frame_counter;
        if (getenv("BOF_HUD_LOG")) fprintf(stderr, "[tts] caption at frame %d: %s\n", snes_frame_counter, s_caption); }
    s_len = 0;
}

/* The hooks can run twice for one execution of their instruction (seen in battle text, where the guest is
 * resumed mid-routine: "aacqquirredd"). Every real glyph or code has moved one of the text pointers -- main
 * text [$02] (DP+2), dictionary [$05], variable buffer [$18] -- so a call whose direct page and pointers are
 * those of the previous call is the same instruction again, and is skipped. */
static int repeat_of_last(const CpuState *cpu, int kind)
{
    static uint8_t last[12];
    static uint16_t last_d;
    static int last_kind = -1, last_frame = -1;
    uint8_t key[12];
    const unsigned d = cpu->D;
    for (int i = 0; i < 4; i++) key[i] = g_ram[(d + 2 + i) & 0xFFFF];        /* $02-$05 */
    for (int i = 0; i < 2; i++) key[4 + i] = g_ram[(d + 5 + i) & 0xFFFF];    /* $05-$06 */
    for (int i = 0; i < 3; i++) key[6 + i] = g_ram[(d + 0x18 + i) & 0xFFFF]; /* $18-$1A */
    key[9] = g_ram[(d + 0x0B) & 0xFFFF];
    key[10] = (uint8_t)cpu->A; key[11] = (uint8_t)cpu->X;
    const int same = kind == last_kind && d == last_d && last_frame == snes_frame_counter && !memcmp(key, last, sizeof key);
    memcpy(last, key, sizeof key); last_d = (uint16_t)d; last_kind = kind; last_frame = snes_frame_counter;
    if (same) { static int n; if (n++ < 3) fprintf(stderr, "[tts] hook ran twice for one instruction at frame %d; skipped\n", snes_frame_counter); }
    return same;
}

uint32 BofTtsGlyph(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!(s_on || s_captions) || !snesrecomp_host_frame_is_live() || repeat_of_last(cpu, 0)) return 0;
    const unsigned c = cpu->A & 0xFF;
    const int ch = map_char(c);
    if (ch >= 0) put(ch);
    else if (!s_unknown_logged[c]) { s_unknown_logged[c] = 1; fprintf(stderr, "[tts] character code %02X is not mapped; left out\n", c); }
    return 0;
}

uint32 BofTtsCode(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!(s_on || s_captions) || !snesrecomp_host_frame_is_live() || repeat_of_last(cpu, 1)) return 0;
    switch ((cpu->X & 0xFF) >> 1) {
    case 0x02: put(' '); break;                 /* new line */
    case 0x01: case 0x04: flush_page(); break;  /* end of message, end of page */
    default: break;
    }
    return 0;
}

/* ---------------------------------------------------------------- captions (HUD, src/bof_hud.c) */

/* The last complete page, word-wrapped at 30 characters, in a box at the top of the picture: shown for 2 s plus
 * 1/15 s a character of emulated time, or until the next page. */
int BofTtsCaptionDraw(uint32_t *px, int stride, int w, int h)
{
    if (!s_captions || s_caption_frame < 0 || !BofHudPictureVisible()) return 0;
    const int len = (int)strlen(s_caption), age = snes_frame_counter - s_caption_frame;
    if (age < 0 || age > 120 + 4 * len) return 0;
    enum { kCols = 30, kRows = 5 };
    char lines[kRows][kCols + 1];
    int n = 0;
    const char *p = s_caption;
    while (*p && n < kRows) {
        while (*p == ' ') p++;
        int take = (int)strlen(p);
        if (take > kCols) { take = kCols; while (take > 0 && p[take] != ' ') take--; if (!take) take = kCols; }
        for (int i = 0; i < take; i++) {
            char c = p[i];
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            if (c < 32 || c > 90) c = ' ';
            lines[n][i] = c;
        }
        lines[n][take] = 0;
        n++;
        p += take;
    }
    if (!n) return 0;
    const int bw = 16 * kCols + 16, bh = 20 * n + 12, x = (w - bw) / 2, y = 16;
    snes_ovl_fill_rect(px, stride, h, x, y, bw, bh, 0xD0000000u);
    snes_ovl_stroke_rect(px, stride, h, x, y, bw, bh, 0xFFC8D0E0u);
    for (int i = 0; i < n; i++) snes_ovl_draw_text(px, stride, h, x + 8, y + 8 + 20 * i, lines[i], 0xFFFFFFFFu, 2);
    return 1;
}

/* ---------------------------------------------------------------- options */

static void write_word(const char *file, const char *word)
{
    char path[1024];
    if (!snesrecomp_exe_dir_path(file, path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (f) { fprintf(f, "%s\n", word); fclose(f); }
}
static int read_word(const char *file, char *out, size_t cap)
{
    char path[1024];
    out[0] = 0;
    if (!snesrecomp_exe_dir_path(file, path, sizeof path)) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char fmt[16];
    snprintf(fmt, sizeof fmt, "%%%ds", (int)cap - 1);
    const int ok = fscanf(f, fmt, out) == 1;
    fclose(f);
    return ok;
}

static void arm(int on)
{
    if (!snes_mod_hook_arm(kGlyphHook, on != 0) || !snes_mod_hook_arm(kCodeHook, on != 0))
        fprintf(stderr, "[tts] no mod_hook at $80BA6E/$80BA48 in this build; dialogue cannot be read aloud\n");
    s_len = 0;
}

static void settings_changed(void)
{
#ifdef _WIN32
    InterlockedIncrement(&s_settings_gen);
#endif
}

static int on_get(void *ud) { (void)ud; return s_on; }
static void on_set(void *ud, int v) { (void)ud; s_on = v != 0; write_word("tts.txt", kOnOff[s_on]); arm(s_on || s_captions); }
static int cap_get(void *ud) { (void)ud; return s_captions; }
static void cap_set(void *ud, int v)
{
    (void)ud;
    s_captions = v != 0;
    write_word("tts_captions.txt", kOnOff[s_captions]);
    if (!s_captions) s_caption_frame = -1;
    arm(s_on || s_captions);
}
static int rate_get(void *ud) { (void)ud; return s_rate; }
static void rate_set(void *ud, int v) { (void)ud; if (v < 0 || v > 3) return; s_rate = v; write_word("tts_rate.txt", kRateNames[v]); settings_changed(); }
static int voice_get(void *ud) { (void)ud; return s_voice; }
static void voice_set(void *ud, int v)
{
    (void)ud;
    if (v < 0 || v > s_voice_count) return;
    s_voice = v;
    write_word("tts_voice.txt", v ? s_voice_ids[v - 1] : "default");
    settings_changed();
}
static int off_dimmed(void *ud) { (void)ud; return !s_on; }

void BofTtsOnMachineReady(void)
{
    char word[96];
    if (read_word("tts.txt", word, sizeof word)) s_on = !strcmp(word, "on");
    if (read_word("tts_captions.txt", word, sizeof word)) s_captions = !strcmp(word, "on");
    if (read_word("tts_rate.txt", word, sizeof word))
        for (int i = 0; i < 4; i++) if (!strcmp(word, kRateNames[i])) s_rate = i;
    enumerate_voices();
    snprintf(s_voice_labels[0], sizeof s_voice_labels[0], "DEFAULT");
    for (int i = 0; i <= s_voice_count; i++) s_voice_choices[i] = s_voice_labels[i];
    if (read_word("tts_voice.txt", word, sizeof word))
        for (int i = 0; i < s_voice_count; i++) if (!strcmp(word, s_voice_ids[i])) s_voice = i + 1;
    const char *e = getenv("BOF_TTS");
    if (e) s_on = !strcmp(e, "on");
    e = getenv("BOF_TTS_RATE");
    if (e) for (int i = 0; i < 4; i++) if (!strcmp(e, kRateNames[i])) s_rate = i;
#ifdef _WIN32
    e = getenv("BOF_TTS_LOG");
    if (e) snprintf(s_log_path, sizeof s_log_path, "%s", e);
    e = getenv("BOF_TTS_WAV");
    if (e) snprintf(s_wav_path, sizeof s_wav_path, "%s", e);
#endif
    e = getenv("BOF_TTS_CAPTIONS");
    if (e) s_captions = !strcmp(e, "on");
    if (s_on || s_captions) arm(1);

    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "READ DIALOGUE ALOUD";
    it.choices = kOnOffText;
    it.count = 2;
    it.get = on_get;
    it.set = on_set;
#ifdef _WIN32
    it.help = "Reads each page of dialogue aloud with a Windows voice when the page is complete. Applies at once.";
#else
    it.help = "Windows only for now.";
#endif
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "SPEECH RATE";
    it.choices = kRateText;
    it.count = 4;
    it.get = rate_get;
    it.set = rate_set;
    it.indent = 1;
    it.dimmed = off_dimmed;
    it.help = "How fast the voice reads.";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "VOICE";
    it.choices = s_voice_choices;
    it.count = s_voice_count + 1;
    it.get = voice_get;
    it.set = voice_set;
    it.indent = 1;
    it.dimmed = off_dimmed;
    it.help = "The Windows voices installed on this computer. Default: the one chosen in Windows' speech settings.";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "DIALOGUE CAPTIONS";
    it.choices = kOnOffText;
    it.count = 2;
    it.get = cap_get;
    it.set = cap_set;
    it.help = "Shows each completed page of dialogue again in large plain letters at the top of the picture, with or "
              "without the voice. Applies at once.";
    snes_settings_menu_add(&it);
}

void BofTtsOnShutdown(void)
{
#ifdef _WIN32
    if (!s_thread) return;
    s_quit = 1;
    SetEvent(s_wake);
    WaitForSingleObject(s_thread, 5000);
    CloseHandle(s_thread);
    s_thread = NULL;
#endif
}
