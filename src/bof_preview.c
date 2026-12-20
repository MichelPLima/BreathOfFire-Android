/* Before/after display preview (M16): a page over the paused game where the shader and the smoothing can be
 * changed while the picture behind shows the setting as it was when the page opened (left of a divider, BEFORE)
 * beside the one being tried (right of it, AFTER).
 *
 * Honest by construction: both halves are drawn by the presenter itself (snesrecomp_desktop_set_preview, OpenGL):
 * the left half is the baseline shader chain and filtering as taken when the page opened, the right half the live
 * chain, each pixel for pixel what that path draws alone (snesrecomp docs/TITLE_UI_HOOKS.md, "Split preview").
 * Only the rows the presenter can draw twice are offered: shader and smoothing. Pixel shape, whole-number scaling,
 * widescreen and the colour filter change both halves at once, so they are not on this page.
 *
 * The rows write the host's own settings (g_config.shader / linear_filtering, which config.h lets a title write),
 * then snesrecomp_set_vsync(current) has the presenter rebuild itself and marks config.ini for saving, exactly as
 * the host's own SHADER row does. A: keep and close. B / Esc: put both back as they were and close.
 *
 * The page sits after the shader chain (after_shader), so its text is never filtered, and it is transparent
 * except for a strip at the bottom. Its width follows the picture (twice the field width, widescreen included),
 * so the divider and the labels line up with the presenter's split.
 *
 * Divider: L / R shoulder buttons, [ and ] on the keyboard, or drag it with the mouse.
 * Option: preview_split.txt (on / off) beside the game, launcher row "Before/after split" and in-game row
 * BEFORE/AFTER SPLIT; off shows the page without the split (the change then fills the picture).
 *
 * Tests (nothing else uses them):
 *   BOF_PREVIEW_AT=<frame>   open the page at that snes_frame_counter
 *   BOF_PREVIEW_TEST=1       key S (SNESRECOMP_PANEL_SCRIPT "K115") asks the OpenGL presenter for a screenshot of
 *                            the next fully composited frame (screenshots/*.bmp), and each change is logged. */
#include "bof_preview.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <strings.h>
#define _stricmp strcasecmp
#endif

#include "common_rtl.h"
#include "config.h"
#include "host_main.h"
#include "host_api.h"
#include "host_paths.h"
#include "opengl.h"
#include "present_preview.h"
#include "snes_overlay_draw.h"
#include "snes_overlay_panel.h"
#include "snes_settings_menu.h"

extern int snes_frame_counter;

enum { kH = 448, kMaxW = 2 * 1024, kStripH = 124, kMaxShaders = 32 };
static uint32_t s_px[kMaxW * kH];
static int s_w = 512;

/* ---- the shader list: "NONE", then assets/shaders/*.glslp / *.slangp sorted by label, as the host lists them */
static char s_path[kMaxShaders][96];
static char s_label[kMaxShaders][40];
static int s_count;

static void add_shader(const char *file)
{
    const size_t n = strlen(file);
    size_t ext = 0;
    if (n >= 7 && !_stricmp(file + n - 7, ".slangp")) ext = 7;
    else if (n >= 6 && !_stricmp(file + n - 6, ".glslp")) ext = 6;
    if (!ext || n > 60 || s_count >= kMaxShaders) return;
    const int i = s_count++;
    snprintf(s_path[i], sizeof s_path[i], "assets/shaders/%s", file);
    size_t k = 0;
    for (; k < n - ext && k + 1 < sizeof s_label[i]; k++) {
        const char c = file[k];
        s_label[i][k] = c == '_' ? ' ' : (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
    }
    s_label[i][k] = 0;
}

static void scan_shaders(void)
{
    s_count = 1;
    snprintf(s_label[0], sizeof s_label[0], "NONE");
    s_path[0][0] = 0;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    static const char *const kPatterns[] = { "assets\\shaders\\*.glslp", "assets\\shaders\\*.slangp" };
    for (int p = 0; p < 2; p++) {
        HANDLE h = FindFirstFileA(kPatterns[p], &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) add_shader(fd.cFileName); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir("assets/shaders");
    if (d) { struct dirent *e; while ((e = readdir(d)) != NULL) add_shader(e->d_name); closedir(d); }
#endif
    for (int a = 1; a < s_count; a++)
        for (int b = a + 1; b < s_count; b++)
            if (strcmp(s_label[a], s_label[b]) > 0) {
                char t[96];
                memcpy(t, s_label[a], sizeof s_label[a]); memcpy(s_label[a], s_label[b], sizeof s_label[a]); memcpy(s_label[b], t, sizeof s_label[a]);
                memcpy(t, s_path[a], sizeof t); memcpy(s_path[a], s_path[b], sizeof t); memcpy(s_path[b], t, sizeof t);
            }
}

static int shader_index(void)
{
    const char *cur = g_config.shader ? g_config.shader : "";
    if (!cur[0]) return 0;
    const char *a = strrchr(cur, '/'), *b = strrchr(cur, '\\');
    const char *base = a > b ? a + 1 : b ? b + 1 : cur;
    for (int i = 1; i < s_count; i++)
        if (!strcmp(base, strrchr(s_path[i], '/') + 1)) return i;
    return -1;   /* a preset the list does not hold (config.ini edited by hand) */
}

/* ---- the option: split on / off ---- */
static int s_split_on = 1;
static const char *const kOnOff[] = { "OFF", "ON" };

static void split_load(void)
{
    char path[1024], word[16] = "";
    if (snesrecomp_exe_dir_path("preview_split.txt", path, sizeof path)) {
        FILE *f = fopen(path, "r");
        if (f) { if (fscanf(f, "%15s", word) == 1) s_split_on = strcmp(word, "off") != 0; fclose(f); }
    }
}
static int split_get(void *ud) { (void)ud; return s_split_on; }
static void split_set(void *ud, int v)
{
    (void)ud;
    s_split_on = v != 0;
    char path[1024];
    if (!snesrecomp_exe_dir_path("preview_split.txt", path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "[preview] cannot write %s\n", path); return; }
    fprintf(f, "%s\n", s_split_on ? "on" : "off");
    fclose(f);
}

/* ---- the page ---- */
static int s_id = -1, s_open, s_close, s_test, s_gl;
static long s_open_at = -1;
static int s_row;                       /* 0 shader, 1 smoothing */
static float s_split = 0.5f;
static int s_before_shader, s_before_linear;
static const char *s_before_shader_ptr;   /* the exact g_config.shader of the baseline, for an unlisted preset */
static int s_dragging;

static void apply(void)
{
    snesrecomp_set_vsync(snesrecomp_get_vsync());   /* rebuilds the presenter, marks config.ini for saving */
    if (s_test) {
        const int i = shader_index();
        fprintf(stderr, "[preview] live: shader %s, smooth %s | before: shader %s, smooth %s, split %.2f\n",
                i >= 0 ? s_label[i] : "(other)", g_config.linear_filtering ? "on" : "off",
                s_before_shader >= 0 ? s_label[s_before_shader] : "(other)", s_before_linear ? "on" : "off", s_split);
    }
}

static void push_split(void)
{
    s_gl = snesrecomp_desktop_set_preview(&(SnesPresentPreview){ .active = s_split_on, .split = s_split });
}

static void set_shader(int i)
{
    if (i < 0 || i >= s_count) return;
    g_config.shader = i ? s_path[i] : NULL;
    apply();
}

static void change(int dir)
{
    if (s_row == 0) {
        int i = shader_index();
        if (i < 0) i = 0;
        set_shader((i + dir + s_count) % s_count);
    } else {
        g_config.linear_filtering = !g_config.linear_filtering;
        apply();
    }
}

static void move_split(float d)
{
    s_split += d;
    if (s_split < 0.0f) s_split = 0.0f;
    if (s_split > 1.0f) s_split = 1.0f;
    push_split();
}

static void undo_and_close(void)
{
    g_config.shader = s_before_shader >= 0 ? (s_before_shader ? s_path[s_before_shader] : NULL) : s_before_shader_ptr;
    g_config.linear_filtering = s_before_linear != 0;
    apply();
    s_close = 1;
}

static void begin(void)
{
    s_open = 1; s_close = 0; s_row = 0; s_split = 0.5f; s_dragging = 0;
    scan_shaders();
    s_before_shader = shader_index();
    s_before_shader_ptr = g_config.shader;
    s_before_linear = g_config.linear_filtering;
    /* The baseline is taken now, before any row changes the presenter. */
    s_gl = snesrecomp_desktop_set_preview(&(SnesPresentPreview){ .active = s_split_on, .split = s_split, .baseline = 1 });
    if (s_test) fprintf(stderr, "[preview] opened (opengl split %s)\n", s_gl ? "available" : "not available");
}

static void text(int x, int y, const char *s, uint32_t col) { snes_ovl_draw_text(s_px, s_w, kH, x, y, s, col, 2); }
static int text_w(const char *s) { return 16 * (int)strlen(s); }

/* A label with a dark backing, so it reads over any picture. */
static void tag(int x, int y, const char *s, uint32_t col)
{
    snes_ovl_fill_rect(s_px, s_w, kH, x - 6, y - 5, text_w(s) + 12, 26, 0xD0101418u);
    text(x, y, s, col);
}

static void render(void)
{
    const uint32_t strip = 0xE80F1118u, edge = 0xFF5A6478u, white = 0xFFFFFFFFu, dim = 0xFF98A0B0u, gold = 0xFFFFD24Du;
    memset(s_px, 0, sizeof(uint32_t) * (size_t)s_w * kH);
    const int sy = kH - kStripH;
    char a[80], b[80];
    const int live = shader_index();
    if (s_split_on && s_gl) {
        const int x = (int)(s_split * (float)s_w + 0.5f);
        snprintf(a, sizeof a, "BEFORE");
        snprintf(b, sizeof b, "AFTER");
        if (x > 120) tag(x - 16 - text_w(a), 14, a, white);
        if (x < s_w - 100) tag(x + 16, 14, b, gold);
        /* A grab handle on the divider, which the presenter itself draws (2 px). */
        snes_ovl_fill_rect(s_px, s_w, kH, x - 7, sy / 2 - 18, 14, 36, 0xE0E8ECF4u);
        snes_ovl_stroke_rect(s_px, s_w, kH, x - 7, sy / 2 - 18, 14, 36, 0xFF20242Cu);
    }
    snes_ovl_fill_rect(s_px, s_w, kH, 0, sy, s_w, kStripH, strip);
    snes_ovl_fill_rect(s_px, s_w, kH, 0, sy, s_w, 2, edge);
    const int x0 = s_w / 2 - 240;
    text(x0, sy + 10, "DISPLAY: BEFORE / AFTER", gold);
    if (!s_gl) text(x0, sy + 30, "SPLIT NEEDS THE OPENGL RENDERER", dim);
    else if (!s_split_on) text(x0, sy + 30, "SPLIT OFF: THE CHANGE FILLS THE PICTURE", dim);
    else {
        snprintf(a, sizeof a, "BEFORE: %s%s", s_before_shader >= 0 ? s_label[s_before_shader] : "OTHER",
                 s_before_linear ? ", SMOOTH" : "");
        text(x0, sy + 30, a, dim);
    }
    static const char *const kRows[] = { "SHADER", "SMOOTH PICTURE" };
    for (int r = 0; r < 2; r++) {
        const int y = sy + 54 + 22 * r;
        const uint32_t col = r == s_row ? white : dim;
        if (r == s_row) snes_ovl_fill_rect(s_px, s_w, kH, x0 - 8, y - 4, 496, 22, 0x60406080u);
        text(x0, y, kRows[r], col);
        snprintf(a, sizeof a, "< %s >", r == 0 ? (live >= 0 ? s_label[live] : "OTHER") : g_config.linear_filtering ? "ON" : "OFF");
        text(x0 + 480 - text_w(a), y, a, r == s_row ? gold : col);
    }
    text(x0, sy + 102, s_split_on && s_gl ? "L/R: DIVIDER  A: KEEP  B: UNDO" : "A: KEEP  B: UNDO", dim);
}

static int open_requested(void)
{
    if (s_open_at >= 0 && snes_frame_counter >= s_open_at) { s_open_at = -1; return 1; }
    return 0;
}
static int is_open(void) { return !s_close; }
static void on_close(void) { s_open = 0; s_close = 0; }

static void poll_nav(uint32_t pad, uint32_t ticks)
{
    static uint32_t prev, held_since, last_rep;
    const uint32_t press = pad & ~prev;
    prev = pad;
    if (!s_open) return;
    uint32_t act = press;
    /* Held Left/Right/L/R repeat, like the settings menu. */
    const uint32_t rep = SNES_PAD_LEFT | SNES_PAD_RIGHT | SNES_PAD_L | SNES_PAD_R;
    if (press & rep) { held_since = ticks; last_rep = ticks; }
    else if ((pad & rep) && ticks - held_since >= SNES_OVL_REPEAT_DELAY && ticks - last_rep >= SNES_OVL_REPEAT_RATE) {
        act |= pad & rep;
        last_rep = ticks;
    }
    if (act & SNES_PAD_UP) s_row = (s_row + 1) % 2;
    if (act & SNES_PAD_DOWN) s_row = (s_row + 1) % 2;
    if (act & SNES_PAD_LEFT) change(-1);
    if (act & SNES_PAD_RIGHT) change(+1);
    if (act & SNES_PAD_L) move_split(-0.05f);
    if (act & SNES_PAD_R) move_split(+0.05f);
    if (press & SNES_PAD_A) s_close = 1;
    else if (press & SNES_PAD_B) undo_and_close();
}

static void handle_key(int key, int repeat)
{
    (void)repeat;
    if (key == 27 || key == 8) undo_and_close();
    else if (key == '[') move_split(-0.05f);
    else if (key == ']') move_split(+0.05f);
    else if (key == 's' && s_test) { OpenGLRenderer_RequestScreenshot(); fprintf(stderr, "[preview] screenshot requested\n"); }
}

static void handle_mouse(const SnesOverlayMouse *m)
{
    if (!m->inside) { if (m->event == kSnesOverlayMouse_Up) s_dragging = 0; return; }
    const int in_strip = m->y >= kH - kStripH;
    if (m->event == kSnesOverlayMouse_Down && m->button == 1) {
        if (in_strip) {
            const int r = (m->y - (kH - kStripH) - 50) / 22;
            if (r == 0 || r == 1) { s_row = r; change(m->x < s_w / 2 ? -1 : +1); }
        } else s_dragging = 1;
    }
    if (m->event == kSnesOverlayMouse_Up) s_dragging = 0;
    if (s_dragging && s_split_on && (m->event == kSnesOverlayMouse_Down || m->event == kSnesOverlayMouse_Move)) {
        s_split = (float)m->x / (float)s_w;
        move_split(0.0f);
    }
    if (m->event == kSnesOverlayMouse_Wheel && m->wheel_y) move_split(m->wheel_y > 0 ? 0.02f : -0.02f);
}

static int image(const uint32_t **px, int *w, int *h)
{
    if (!s_open) begin();
    int fw = snesrecomp_desktop_frame_width();
    if (fw < 256) fw = 256;
    s_w = 2 * fw > kMaxW ? kMaxW : 2 * fw;
    render();
    *px = s_px; *w = s_w; *h = kH;
    return 1;
}

static void show(void *ud)
{
    (void)ud;
    if (s_id < 0) return;
    snes_settings_menu_close();
    s_close = 0;
    snes_overlay_panel_open(s_id);
}

void BofPreviewOnMachineReady(void)
{
    static const SnesOverlayPanel kPanel = {
        .name = "display before/after", .open_requested = open_requested, .is_open = is_open, .close = on_close,
        .poll_nav = poll_nav, .handle_key = handle_key, .handle_mouse = handle_mouse, .image = image, .after_shader = 1,
    };
    s_id = snes_overlay_panel_register(&kPanel);
    split_load();
    const char *e = getenv("BOF_PREVIEW_AT");
    if (e) s_open_at = atol(e);
    s_test = getenv("BOF_PREVIEW_TEST") != NULL;
    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Action;
    it.label = "COMPARE SHADERS BEFORE/AFTER";
    it.action = show;
    it.help = "Try shaders and smoothing over the paused game: left of the divider as it was, right as you choose. "
              "L/R or the mouse move the divider. A keeps it, B puts it back.";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "BEFORE/AFTER SPLIT";
    it.choices = kOnOff;
    it.count = 2;
    it.get = split_get;
    it.set = split_set;
    it.indent = 1;
    it.help = "On: the compare page shows the old setting beside the new one. Off: the new setting fills the picture.";
    snes_settings_menu_add(&it);
}
