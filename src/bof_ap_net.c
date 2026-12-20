/* Archipelago network client: the protocol on a worker thread (see bof_ap_net.h and docs/ARCHIPELAGO.md).
 *
 * Transport: libcurl WebSocket in detached mode (CURLOPT_CONNECT_ONLY = 2, curl_ws_send / curl_ws_recv), TLS by
 * Schannel for wss://. libcurl offers no permessage-deflate, so the server (Python websockets, which only enables
 * compression when the client asks for it) talks to us uncompressed. A host with no scheme is tried as wss://
 * first, then ws://, as Archipelago's own clients do. libcurl answers the server's pings itself.
 *
 * Protocol (Archipelago "network protocol.md"): RoomInfo -> GetDataPackage (the room's games) -> Connect
 * (items_handling 7: the server sends every item, our own included, so it is the only source of truth) ->
 * Connected -> LocationScouts (every location this game has in the player's ROM) and LocationChecks (all the
 * game has found so far) -> ReceivedItems as they come. ReceivedItems with index 0 replaces the list; an index
 * that does not follow the list asks for Sync. Any failure drops the socket and reconnects with a growing wait
 * (1 s .. 30 s); ConnectionRefused stops until the next start. */
#include "bof_ap_net.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef BOF_ARCHIPELAGO
#include <curl/curl.h>
#include <yyjson.h>
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifdef BOF_ARCHIPELAGO

/* ---------------------------------------------------------------- shared state */

typedef struct NameEntry { int64_t id; int game; char *name; } NameEntry;
typedef struct Player { int slot; char name[64]; char game[64]; } Player;

static CRITICAL_SECTION s_lock;
static HANDLE s_thread;
static volatile LONG s_stop;
static BofApNetConfig s_cfg;

static int s_state;
static char s_status[160];
static char s_seed[96];
static int s_room_seen;
static int s_slot, s_team;

static BofApNetItem *s_recv;  static int s_recv_n, s_recv_cap;
static BofApNetItem *s_scout; static int s_scout_n, s_scout_cap;
static int64_t *s_checked;    static int s_checked_n, s_checked_cap;   /* every location reported, for resends */
static int64_t *s_unsent;     static int s_unsent_n, s_unsent_cap;    /* reported, not yet sent */
static int64_t *s_scout_ids;  static int s_scout_ids_n;
static int s_goal, s_goal_sent;

static char s_games[64][64]; static int s_games_n;                  /* games named in the data packages */
static NameEntry *s_names;    static int s_names_n, s_names_cap;     /* item names, all games */
static Player s_players[256]; static int s_players_n;

#define GROW(arr, n, cap, T) do { if ((n) >= (cap)) { int c_ = (cap) ? (cap) * 2 : 64; T *p_ = (T *)realloc((arr), sizeof(T) * (size_t)c_); if (!p_) break; (arr) = p_; (cap) = c_; } } while (0)

static void set_status(int state, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    EnterCriticalSection(&s_lock);
    s_state = state;
    vsnprintf(s_status, sizeof s_status, fmt, ap);
    LeaveCriticalSection(&s_lock);
    va_end(ap);
    fprintf(stderr, "[ap] %s\n", s_status);
}

static int game_index(const char *game)
{
    for (int i = 0; i < s_games_n; i++) if (!strcmp(s_games[i], game)) return i;
    if (s_games_n >= 64) return -1;
    snprintf(s_games[s_games_n], sizeof s_games[0], "%s", game);
    return s_games_n++;
}

/* ---------------------------------------------------------------- json helpers */

static int64_t jint(yyjson_val *v)
{
    if (yyjson_is_uint(v)) return (int64_t)yyjson_get_uint(v);
    if (yyjson_is_sint(v)) return yyjson_get_sint(v);
    if (yyjson_is_real(v)) return (int64_t)yyjson_get_real(v);
    return 0;
}

static void read_item(yyjson_val *o, BofApNetItem *it)
{
    it->item = jint(yyjson_obj_get(o, "item"));
    it->location = jint(yyjson_obj_get(o, "location"));
    it->player = (int)jint(yyjson_obj_get(o, "player"));
    it->flags = (int)jint(yyjson_obj_get(o, "flags"));
}

/* ---------------------------------------------------------------- socket */

typedef struct Conn { CURL *curl; char *msg; size_t msg_n, msg_cap; } Conn;

static int ws_send_text(Conn *c, const char *text, size_t n)
{
    size_t off = 0;
    int spins = 0;
    while (off < n) {
        size_t sent = 0;
        const CURLcode r = curl_ws_send(c->curl, text + off, n - off, &sent, 0, CURLWS_TEXT);
        off += sent;
        if (r == CURLE_AGAIN) { if (++spins > 2000) return 0; Sleep(5); continue; }
        if (r != CURLE_OK) { fprintf(stderr, "[ap] send failed: %s\n", curl_easy_strerror(r)); return 0; }
    }
    return 1;
}

static int send_doc(Conn *c, yyjson_mut_doc *doc)
{
    size_t n = 0;
    char *s = yyjson_mut_write(doc, 0, &n);
    int ok = s && ws_send_text(c, s, n);
    free(s);
    yyjson_mut_doc_free(doc);
    return ok;
}

/* One packet in a one-element array: [{"cmd": cmd, ...}]. */
static yyjson_mut_doc *packet(const char *cmd, yyjson_mut_val **obj)
{
    yyjson_mut_doc *d = yyjson_mut_doc_new(NULL);
    yyjson_mut_val *arr = yyjson_mut_arr(d);
    yyjson_mut_doc_set_root(d, arr);
    *obj = yyjson_mut_obj(d);
    yyjson_mut_arr_append(arr, *obj);
    yyjson_mut_obj_add_str(d, *obj, "cmd", cmd);
    return d;
}

static int send_location_list(Conn *c, const char *cmd, const int64_t *ids, int n, int hint)
{
    if (n <= 0) return 1;
    yyjson_mut_val *o;
    yyjson_mut_doc *d = packet(cmd, &o);
    yyjson_mut_val *a = yyjson_mut_arr(d);
    for (int i = 0; i < n; i++) yyjson_mut_arr_add_sint(d, a, ids[i]);
    yyjson_mut_obj_add_val(d, o, "locations", a);
    if (hint >= 0) yyjson_mut_obj_add_int(d, o, "create_as_hint", hint);
    return send_doc(c, d);
}

static int send_goal(Conn *c)
{
    yyjson_mut_val *o;
    yyjson_mut_doc *d = packet("StatusUpdate", &o);
    yyjson_mut_obj_add_int(d, o, "status", 30);   /* ClientStatus.CLIENT_GOAL */
    return send_doc(c, d);
}

/* ---------------------------------------------------------------- packets in */

static int handle_room_info(Conn *c, yyjson_val *p)
{
    yyjson_val *seed = yyjson_obj_get(p, "seed_name");
    EnterCriticalSection(&s_lock);
    snprintf(s_seed, sizeof s_seed, "%s", yyjson_get_str(seed) ? yyjson_get_str(seed) : "");
    s_room_seen = 1;
    LeaveCriticalSection(&s_lock);
    /* the data package for the room's games: item names for "Got ..." / "Sent ..." */
    yyjson_mut_val *o;
    yyjson_mut_doc *d = packet("GetDataPackage", &o);
    yyjson_mut_val *g = yyjson_mut_arr(d);
    yyjson_val *games = yyjson_obj_get(p, "games");
    size_t i, max;
    yyjson_val *v;
    yyjson_arr_foreach(games, i, max, v) if (yyjson_get_str(v)) yyjson_mut_arr_add_strcpy(d, g, yyjson_get_str(v));
    yyjson_mut_obj_add_val(d, o, "games", g);
    if (!send_doc(c, d)) return 0;

    d = packet("Connect", &o);
    yyjson_mut_obj_add_strcpy(d, o, "password", s_cfg.password);
    yyjson_mut_obj_add_strcpy(d, o, "game", s_cfg.game);
    yyjson_mut_obj_add_strcpy(d, o, "name", s_cfg.slot);
    yyjson_mut_obj_add_strcpy(d, o, "uuid", s_cfg.uuid);
    yyjson_mut_val *ver = yyjson_mut_obj(d);
    yyjson_mut_obj_add_int(d, ver, "major", s_cfg.version[0]);
    yyjson_mut_obj_add_int(d, ver, "minor", s_cfg.version[1]);
    yyjson_mut_obj_add_int(d, ver, "build", s_cfg.version[2]);
    yyjson_mut_obj_add_str(d, ver, "class", "Version");
    yyjson_mut_obj_add_val(d, o, "version", ver);
    yyjson_mut_obj_add_int(d, o, "items_handling", 7);
    yyjson_mut_obj_add_val(d, o, "tags", yyjson_mut_arr(d));
    yyjson_mut_obj_add_bool(d, o, "slot_data", true);
    if (!send_doc(c, d)) return 0;
    set_status(kBofApNet_Room, "Joining room %s as %s", s_seed, s_cfg.slot);
    return 1;
}

static void handle_data_package(yyjson_val *p)
{
    yyjson_val *games = yyjson_obj_get(yyjson_obj_get(p, "data"), "games");
    size_t i, max, j, jmax;
    yyjson_val *k, *v, *k2, *v2;
    EnterCriticalSection(&s_lock);
    yyjson_obj_foreach(games, i, max, k, v) {
        const int gi = game_index(yyjson_get_str(k));
        if (gi < 0) continue;
        yyjson_obj_foreach(yyjson_obj_get(v, "item_name_to_id"), j, jmax, k2, v2) {
            GROW(s_names, s_names_n, s_names_cap, NameEntry);
            if (s_names_n >= s_names_cap) break;
            s_names[s_names_n].id = jint(v2);
            s_names[s_names_n].game = gi;
            s_names[s_names_n].name = _strdup(yyjson_get_str(k2));
            s_names_n++;
        }
    }
    LeaveCriticalSection(&s_lock);
}

static void read_players(yyjson_val *p)
{
    yyjson_val *info = yyjson_obj_get(p, "slot_info");
    size_t i, max;
    yyjson_val *k, *v;
    s_players_n = 0;
    yyjson_obj_foreach(info, i, max, k, v) {
        if (s_players_n >= 256) break;
        Player *pl = &s_players[s_players_n++];
        pl->slot = atoi(yyjson_get_str(k));
        snprintf(pl->name, sizeof pl->name, "%s", yyjson_get_str(yyjson_obj_get(v, "name")) ? yyjson_get_str(yyjson_obj_get(v, "name")) : "?");
        snprintf(pl->game, sizeof pl->game, "%s", yyjson_get_str(yyjson_obj_get(v, "game")) ? yyjson_get_str(yyjson_obj_get(v, "game")) : "");
    }
    /* aliases from "players" win over slot names */
    yyjson_val *pls = yyjson_obj_get(p, "players");
    yyjson_arr_foreach(pls, i, max, v) {
        const int slot = (int)jint(yyjson_obj_get(v, "slot"));
        const char *alias = yyjson_get_str(yyjson_obj_get(v, "alias"));
        for (int q = 0; q < s_players_n; q++)
            if (s_players[q].slot == slot && alias && *alias) snprintf(s_players[q].name, sizeof s_players[q].name, "%s", alias);
    }
}

static int handle_connected(Conn *c, yyjson_val *p)
{
    EnterCriticalSection(&s_lock);
    s_slot = (int)jint(yyjson_obj_get(p, "slot"));
    s_team = (int)jint(yyjson_obj_get(p, "team"));
    read_players(p);
    /* everything ever reported goes out again: the server ignores repeats */
    const int n = s_checked_n;
    int64_t *all = n ? (int64_t *)malloc(sizeof(int64_t) * (size_t)n) : NULL;
    if (all) memcpy(all, s_checked, sizeof(int64_t) * (size_t)n);
    s_unsent_n = 0;
    const int goal = s_goal;
    const int sn = s_scout_ids_n;
    int64_t *scout = sn ? (int64_t *)malloc(sizeof(int64_t) * (size_t)sn) : NULL;
    if (scout) memcpy(scout, s_scout_ids, sizeof(int64_t) * (size_t)sn);
    LeaveCriticalSection(&s_lock);
    set_status(kBofApNet_Connected, "Connected as %s (slot %d)", s_cfg.slot, s_slot);
    int ok = 1;
    if (scout) ok &= send_location_list(c, "LocationScouts", scout, sn, 0);
    if (all) ok &= send_location_list(c, "LocationChecks", all, n, -1);
    if (goal) { ok &= send_goal(c); s_goal_sent = 1; }
    free(all); free(scout);
    return ok;
}

static int handle_received(Conn *c, yyjson_val *p)
{
    const int64_t index = jint(yyjson_obj_get(p, "index"));
    yyjson_val *items = yyjson_obj_get(p, "items");
    size_t i, max;
    yyjson_val *v;
    EnterCriticalSection(&s_lock);
    if (index == 0) s_recv_n = 0;
    const int in_order = index == s_recv_n;
    if (in_order)
        yyjson_arr_foreach(items, i, max, v) {
            GROW(s_recv, s_recv_n, s_recv_cap, BofApNetItem);
            if (s_recv_n >= s_recv_cap) break;
            read_item(v, &s_recv[s_recv_n++]);
        }
    const int total = s_recv_n;
    LeaveCriticalSection(&s_lock);
    if (!in_order) {
        fprintf(stderr, "[ap] ReceivedItems index %lld after %d items: Sync\n", (long long)index, total);
        yyjson_mut_val *o;
        return send_doc(c, packet("Sync", &o));
    }
    fprintf(stderr, "[ap] received items: %d in all\n", total);
    return 1;
}

static void handle_location_info(yyjson_val *p)
{
    size_t i, max;
    yyjson_val *v;
    EnterCriticalSection(&s_lock);
    yyjson_arr_foreach(yyjson_obj_get(p, "locations"), i, max, v) {
        BofApNetItem it;
        read_item(v, &it);
        int k = 0;
        for (; k < s_scout_n; k++) if (s_scout[k].location == it.location) break;
        if (k == s_scout_n) { GROW(s_scout, s_scout_n, s_scout_cap, BofApNetItem); if (s_scout_n >= s_scout_cap) break; s_scout_n++; }
        s_scout[k] = it;
    }
    const int n = s_scout_n;
    LeaveCriticalSection(&s_lock);
    fprintf(stderr, "[ap] scouted %d locations\n", n);
}

static int handle_message(Conn *c, const char *text, size_t n)
{
    yyjson_doc *doc = yyjson_read(text, n, 0);
    if (!doc) { fprintf(stderr, "[ap] unreadable message (%zu bytes)\n", n); return 1; }
    yyjson_val *root = yyjson_doc_get_root(doc);
    size_t i, max;
    yyjson_val *p;
    int ok = 1;
    yyjson_arr_foreach(root, i, max, p) {
        const char *cmd = yyjson_get_str(yyjson_obj_get(p, "cmd"));
        if (!cmd) continue;
        if (!strcmp(cmd, "RoomInfo")) ok &= handle_room_info(c, p);
        else if (!strcmp(cmd, "DataPackage")) handle_data_package(p);
        else if (!strcmp(cmd, "Connected")) ok &= handle_connected(c, p);
        else if (!strcmp(cmd, "ReceivedItems")) ok &= handle_received(c, p);
        else if (!strcmp(cmd, "LocationInfo")) handle_location_info(p);
        else if (!strcmp(cmd, "ConnectionRefused")) {
            char why[96] = "";
            size_t j, jm;
            yyjson_val *e;
            yyjson_arr_foreach(yyjson_obj_get(p, "errors"), j, jm, e)
                if (yyjson_get_str(e)) { strncat(why, yyjson_get_str(e), sizeof why - strlen(why) - 2); strcat(why, " "); }
            set_status(kBofApNet_Refused, "Refused: %s", why[0] ? why : "no reason given");
            InterlockedExchange(&s_stop, 1);
            ok = 0;
        }
    }
    yyjson_doc_free(doc);
    return ok;
}

/* ---------------------------------------------------------------- worker */

static int pump(Conn *c)
{
    for (;;) {
        char buf[16384];
        size_t got = 0;
        const struct curl_ws_frame *meta = NULL;
        const CURLcode r = curl_ws_recv(c->curl, buf, sizeof buf, &got, &meta);
        if (r == CURLE_AGAIN) return 1;
        if (r != CURLE_OK) { fprintf(stderr, "[ap] connection lost: %s\n", curl_easy_strerror(r)); return 0; }
        if (!meta) return 1;
        if (meta->flags & CURLWS_CLOSE) { fprintf(stderr, "[ap] the server closed the connection\n"); return 0; }
        if (!(meta->flags & (CURLWS_TEXT | CURLWS_BINARY | CURLWS_CONT))) continue;   /* ping/pong */
        if (c->msg_n + got > c->msg_cap) {
            size_t cap = c->msg_cap ? c->msg_cap : 65536;
            while (cap < c->msg_n + got) cap *= 2;
            char *m = (char *)realloc(c->msg, cap);
            if (!m) return 0;
            c->msg = m; c->msg_cap = cap;
        }
        memcpy(c->msg + c->msg_n, buf, got);
        c->msg_n += got;
        if (meta->bytesleft == 0 && !(meta->flags & CURLWS_CONT)) {
            const int ok = handle_message(c, c->msg, c->msg_n);
            c->msg_n = 0;
            if (!ok) return 0;
        }
    }
}

static int flush_out(Conn *c)
{
    EnterCriticalSection(&s_lock);
    const int n = s_state == kBofApNet_Connected ? s_unsent_n : 0;
    int64_t *ids = n ? (int64_t *)malloc(sizeof(int64_t) * (size_t)n) : NULL;
    if (ids) { memcpy(ids, s_unsent, sizeof(int64_t) * (size_t)n); s_unsent_n = 0; }
    const int goal = s_state == kBofApNet_Connected && s_goal && !s_goal_sent;
    if (goal) s_goal_sent = 1;
    LeaveCriticalSection(&s_lock);
    int ok = 1;
    if (ids) { ok &= send_location_list(c, "LocationChecks", ids, n, -1); free(ids); }
    if (goal) ok &= send_goal(c);
    return ok;
}

static int open_url(Conn *c, const char *url)
{
    c->curl = curl_easy_init();
    if (!c->curl) return 0;
    curl_easy_setopt(c->curl, CURLOPT_URL, url);
    curl_easy_setopt(c->curl, CURLOPT_CONNECT_ONLY, 2L);
    curl_easy_setopt(c->curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c->curl, CURLOPT_USERAGENT, "BreathOfFireRecomp-AP");
    const CURLcode r = curl_easy_perform(c->curl);
    if (r != CURLE_OK) {
        fprintf(stderr, "[ap] %s: %s\n", url, curl_easy_strerror(r));
        curl_easy_cleanup(c->curl);
        c->curl = NULL;
        return 0;
    }
    fprintf(stderr, "[ap] connected to %s\n", url);
    return 1;
}

static int connect_any(Conn *c)
{
    char url[400];
    const char *h = s_cfg.host;
    const int has_port = strchr(strstr(h, "://") ? strstr(h, "://") + 3 : h, ':') != NULL;
    char hp[300];
    if (has_port) snprintf(hp, sizeof hp, "%s", strstr(h, "://") ? strstr(h, "://") + 3 : h);
    else snprintf(hp, sizeof hp, "%s:%d", strstr(h, "://") ? strstr(h, "://") + 3 : h, s_cfg.port);
    if (!strncmp(h, "ws://", 5) || !strncmp(h, "wss://", 6)) {
        snprintf(url, sizeof url, "%s://%s", !strncmp(h, "wss", 3) ? "wss" : "ws", hp);
        return open_url(c, url);
    }
    snprintf(url, sizeof url, "wss://%s", hp);
    if (open_url(c, url)) return 1;
    snprintf(url, sizeof url, "ws://%s", hp);
    return open_url(c, url);
}

static DWORD WINAPI worker(LPVOID arg)
{
    (void)arg;
    int wait_ms = 1000;
    while (!s_stop) {
        Conn c = { 0 };
        set_status(kBofApNet_Connecting, "Connecting to %s", s_cfg.host);
        if (connect_any(&c)) {
            wait_ms = 1000;
            while (!s_stop) {
                if (!pump(&c) || !flush_out(&c)) break;
                Sleep(15);
            }
            curl_easy_cleanup(c.curl);
        }
        free(c.msg);
        EnterCriticalSection(&s_lock);
        const int refused = s_state == kBofApNet_Refused;
        if (!refused) { s_state = kBofApNet_Connecting; s_slot = 0; }
        s_goal_sent = 0;
        LeaveCriticalSection(&s_lock);
        if (refused) break;
        for (int t = 0; t < wait_ms && !s_stop; t += 50) Sleep(50);
        if (wait_ms < 30000) wait_ms *= 2;
    }
    return 0;
}

/* ---------------------------------------------------------------- API */

static void ensure_init(void)
{
    static int inited;
    if (!inited) { InitializeCriticalSection(&s_lock); curl_global_init(CURL_GLOBAL_DEFAULT); inited = 1; }
}

void BofApNetStart(const BofApNetConfig *cfg)
{
    ensure_init();
    if (s_thread) return;
    s_cfg = *cfg;
    s_stop = 0;
    s_state = kBofApNet_Connecting;
    s_thread = CreateThread(NULL, 0, worker, NULL, 0, NULL);
}

void BofApNetStop(void)
{
    if (!s_thread) return;
    InterlockedExchange(&s_stop, 1);
    WaitForSingleObject(s_thread, 5000);
    CloseHandle(s_thread);
    s_thread = NULL;
}

int BofApNetStatus(char *text, size_t cap)
{
    if (!s_thread && s_state == kBofApNet_Off) { if (text && cap) text[0] = 0; return kBofApNet_Off; }
    EnterCriticalSection(&s_lock);
    const int st = s_state;
    if (text && cap) snprintf(text, cap, "%s", s_status);
    LeaveCriticalSection(&s_lock);
    return st;
}

int BofApNetWaitRoom(int ms, char *seed_name, size_t cap)
{
    if (!s_thread) return 0;
    for (int t = 0; t <= ms; t += 20) {
        EnterCriticalSection(&s_lock);
        const int seen = s_room_seen, st = s_state;
        if (seen && seed_name) snprintf(seed_name, cap, "%s", s_seed);
        LeaveCriticalSection(&s_lock);
        if (seen) return 1;
        if (st == kBofApNet_Refused) return 0;
        Sleep(20);
    }
    return 0;
}

int BofApNetSlot(void)
{
    if (!s_thread) return 0;
    EnterCriticalSection(&s_lock);
    const int s = s_state == kBofApNet_Connected ? s_slot : 0;
    LeaveCriticalSection(&s_lock);
    return s;
}

int BofApNetReceivedCount(void)
{
    if (!s_thread) return 0;
    EnterCriticalSection(&s_lock);
    const int n = s_recv_n;
    LeaveCriticalSection(&s_lock);
    return n;
}

int BofApNetReceived(int index, BofApNetItem *out)
{
    if (!s_thread) return 0;
    EnterCriticalSection(&s_lock);
    const int ok = index >= 0 && index < s_recv_n;
    if (ok) *out = s_recv[index];
    LeaveCriticalSection(&s_lock);
    return ok;
}

int BofApNetScout(int64_t location, BofApNetItem *out)
{
    if (!s_thread) return 0;
    int ok = 0;
    EnterCriticalSection(&s_lock);
    for (int i = 0; i < s_scout_n; i++) if (s_scout[i].location == location) { *out = s_scout[i]; ok = 1; break; }
    LeaveCriticalSection(&s_lock);
    return ok;
}

static const Player *player_of(int slot)
{
    for (int i = 0; i < s_players_n; i++) if (s_players[i].slot == slot) return &s_players[i];
    return NULL;
}

int BofApNetPlayerName(int player, char *out, size_t cap)
{
    if (!s_thread) return 0;
    EnterCriticalSection(&s_lock);
    const Player *p = player_of(player);
    if (p) snprintf(out, cap, "%s", p->name);
    else if (player == 0) snprintf(out, cap, "Server");
    LeaveCriticalSection(&s_lock);
    return p != NULL || player == 0;
}

int BofApNetPlayerGameIs(int player, const char *game)
{
    if (!s_thread) return 0;
    EnterCriticalSection(&s_lock);
    const Player *p = player_of(player);
    const int is = p && !strcmp(p->game, game);
    LeaveCriticalSection(&s_lock);
    return is;
}

int BofApNetItemName(int64_t item, int player, char *out, size_t cap)
{
    if (!s_thread) return 0;
    int ok = 0;
    EnterCriticalSection(&s_lock);
    const Player *p = player_of(player);
    const int gi = p ? game_index(p->game) : -1;
    for (int i = 0; i < s_names_n; i++)
        if (s_names[i].id == item && (gi < 0 || s_names[i].game == gi)) { snprintf(out, cap, "%s", s_names[i].name); ok = 1; break; }
    LeaveCriticalSection(&s_lock);
    return ok;
}

void BofApNetCheckLocations(const int64_t *ids, int n)
{
    if (!s_thread) return;
    EnterCriticalSection(&s_lock);
    for (int i = 0; i < n; i++) {
        int seen = 0;
        for (int k = 0; k < s_checked_n && !seen; k++) seen = s_checked[k] == ids[i];
        if (seen) continue;
        GROW(s_checked, s_checked_n, s_checked_cap, int64_t);
        GROW(s_unsent, s_unsent_n, s_unsent_cap, int64_t);
        if (s_checked_n >= s_checked_cap || s_unsent_n >= s_unsent_cap) break;
        s_checked[s_checked_n++] = ids[i];
        s_unsent[s_unsent_n++] = ids[i];
    }
    LeaveCriticalSection(&s_lock);
}

void BofApNetGoal(void)
{
    if (!s_thread) return;
    EnterCriticalSection(&s_lock);
    s_goal = 1;
    LeaveCriticalSection(&s_lock);
}

void BofApNetSetScoutList(const int64_t *ids, int n)
{
    ensure_init();   /* may come before the start: kept for the first Connected */
    int64_t *copy = n ? (int64_t *)malloc(sizeof(int64_t) * (size_t)n) : NULL;
    if (copy) memcpy(copy, ids, sizeof(int64_t) * (size_t)n);
    EnterCriticalSection(&s_lock);
    free(s_scout_ids);
    s_scout_ids = copy;
    s_scout_ids_n = copy ? n : 0;
    LeaveCriticalSection(&s_lock);
}

#else /* !BOF_ARCHIPELAGO: a build without the client */

void BofApNetStart(const BofApNetConfig *cfg) { (void)cfg; fprintf(stderr, "[ap] this build has no Archipelago client\n"); }
void BofApNetStop(void) {}
int BofApNetStatus(char *text, size_t cap) { if (text && cap) snprintf(text, cap, "Not in this build"); return kBofApNet_Off; }
int BofApNetWaitRoom(int ms, char *seed_name, size_t cap) { (void)ms; (void)seed_name; (void)cap; return 0; }
int BofApNetSlot(void) { return 0; }
int BofApNetReceivedCount(void) { return 0; }
int BofApNetReceived(int index, BofApNetItem *out) { (void)index; (void)out; return 0; }
int BofApNetScout(int64_t location, BofApNetItem *out) { (void)location; (void)out; return 0; }
int BofApNetItemName(int64_t item, int player, char *out, size_t cap) { (void)item; (void)player; (void)out; (void)cap; return 0; }
int BofApNetPlayerName(int player, char *out, size_t cap) { (void)player; (void)out; (void)cap; return 0; }
int BofApNetPlayerGameIs(int player, const char *game) { (void)player; (void)game; return 0; }
void BofApNetCheckLocations(const int64_t *ids, int n) { (void)ids; (void)n; }
void BofApNetGoal(void) {}
void BofApNetSetScoutList(const int64_t *ids, int n) { (void)ids; (void)n; }

#endif
