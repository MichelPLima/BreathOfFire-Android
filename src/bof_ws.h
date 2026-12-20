#ifndef BOF_WS_H
#define BOF_WS_H

/* A WebSocket client (RFC 6455) with permessage-deflate (RFC 7692), for the Archipelago connection
 * (src/bof_ap_net.c). libcurl opens the TCP connection, and the TLS session by Schannel for wss://
 * (CURLOPT_CONNECT_ONLY = 1, curl_easy_send / curl_easy_recv); the upgrade handshake, the framing and the
 * compression (zlib, raw deflate) are done here, because libcurl's own WebSocket support negotiates no
 * extensions and rejects a frame with RSV1 set. Not thread-safe: one connection belongs to one thread. */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BofWs BofWs;

/* Called once per complete text or binary message (already reassembled and decompressed). Return 0 to make
 * bof_ws_poll stop and report failure. */
typedef int (*BofWsMessageFn)(void *ud, const char *data, size_t n, int binary);

enum { kBofWs_OfferDeflate = 1 };

/* url: ws://host[:port][/path] or wss://... flags: kBofWs_OfferDeflate to ask for permessage-deflate.
 * Returns NULL on failure, with the reason in err. */
BofWs *bof_ws_open(const char *url, int flags, const char *user_agent, char *err, size_t errcap);

/* Sends one text message (compressed when the extension was negotiated). 1 on success. */
int bof_ws_send_text(BofWs *ws, const char *text, size_t n);

/* Reads everything available without blocking, answers pings and the server's close, and hands each complete
 * message to fn. 1 while the connection is good, 0 once it is closed or failed (the reason in bof_ws_error). */
int bof_ws_poll(BofWs *ws, BofWsMessageFn fn, void *ud);

/* Sends a close frame (code 1000), waits up to wait_ms for the server's close, and frees everything. */
void bof_ws_close(BofWs *ws, int wait_ms);

/* The negotiated Sec-WebSocket-Extensions value ("" when none). */
const char *bof_ws_extensions(const BofWs *ws);
int bof_ws_deflate(const BofWs *ws);
const char *bof_ws_error(const BofWs *ws);

/* Tests only (tools/test/ws): trust this PEM CA file, without a revocation check, for wss:// to a local test
 * server. The game never calls it, so it keeps Windows' own certificate store and checks. */
void bof_ws_test_ca_file(const char *path);

#ifdef __cplusplus
}
#endif

#endif
