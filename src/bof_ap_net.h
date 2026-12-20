#ifndef BOF_AP_NET_H
#define BOF_AP_NET_H

/* Archipelago network client (src/bof_ap_net.c): one worker thread speaks the Archipelago protocol over a
 * libcurl WebSocket and keeps the shared state below; the game thread reads and writes it through these calls,
 * each a short locked copy, so the game never waits on the network. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BofApNetConfig {
    char host[256];        /* "host", "host:port", or a ws:// / wss:// URL */
    int port;              /* used when host has no port */
    char slot[64];
    char password[128];
    char game[64];         /* "Breath of Fire" */
    char uuid[40];
    int version[3];        /* the Archipelago version this client speaks */
    int deathlink;         /* start with the DeathLink tag */
} BofApNetConfig;

enum {
    kBofApNet_Off,
    kBofApNet_Connecting,  /* no socket yet, or between attempts */
    kBofApNet_Room,        /* RoomInfo arrived, Connect sent */
    kBofApNet_Connected,   /* Connected arrived: slot known, items flowing */
    kBofApNet_Refused,     /* ConnectionRefused: will not retry until restarted */
};

typedef struct BofApNetItem { int64_t item, location; int player, flags; } BofApNetItem;

void BofApNetStart(const BofApNetConfig *cfg);
void BofApNetStop(void);

/* The state and a one-line description ("Connected as Ryu", "Refused: InvalidSlot", ...). */
int BofApNetStatus(char *text, size_t cap);
/* Waits up to ms for RoomInfo; returns 1 and the room's seed name when it came. */
int BofApNetWaitRoom(int ms, char *seed_name, size_t cap);
int BofApNetSlot(void);                       /* our slot number, 0 before Connected */

/* Every item the server has sent this slot, in its order (ReceivedItems). */
int BofApNetReceivedCount(void);
int BofApNetReceived(int index, BofApNetItem *out);

/* The item placed at one of our locations (LocationScouts at connect). */
int BofApNetScout(int64_t location, BofApNetItem *out);
/* Names from the data package and the room: 0 when unknown. */
int BofApNetItemName(int64_t item, int player, char *out, size_t cap);
int BofApNetPlayerName(int player, char *out, size_t cap);
int BofApNetPlayerGameIs(int player, const char *game);

/* Locations the game found checked (sent now if connected, and again after every reconnect). */
void BofApNetCheckLocations(const int64_t *ids, int n);
/* The goal was reached: StatusUpdate CLIENT_GOAL, now and after every reconnect. */
void BofApNetGoal(void);
/* The locations to scout after Connected (all of this game's locations in the player's ROM). */
void BofApNetSetScoutList(const int64_t *ids, int n);

/* 1 when the room has this location for our slot, 0 when it does not, -1 before the first Connected. */
int BofApNetLocationInRoom(int64_t location);
/* The slot's death_link option from slot_data: 1 / 0, -1 when unknown (not connected yet, or an older world). */
int BofApNetSlotDeathLink(void);
/* DeathLink: switch the tag (ConnectUpdate when connected), send our party's fall, and take one from someone
 * else (1 with its source and cause, once each). */
void BofApNetSetDeathLink(int on);
int BofApNetDeathLink(void);
void BofApNetSendDeath(const char *cause);
int BofApNetTakeDeath(char *source, size_t scap, char *cause, size_t ccap);

#ifdef __cplusplus
}
#endif

#endif
