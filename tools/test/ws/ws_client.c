/* Test client for src/bof_ws.c, driven by tools/test/ws/ws_test.py (cmake --build <dir> --target bof_ws_test).
 *
 * ws_client <url> [--no-deflate] [--ca <pem>]: connects, prints the negotiated extension, then echoes every text
 * message back unchanged (so the server checks both directions byte for byte, compressed or not). "bye" makes the
 * client close the connection itself (code 1000); a close from the server ends it too. Output lines:
 *   OPEN <extensions or ->          RECV <bytes> <crc32>          CLOSED <reason>          FAIL <reason> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>
#include <zlib.h>

#include "bof_ws.h"

#include <windows.h>

typedef struct Ctx { BofWs *ws; int bye; } Ctx;

static int on_message(void *ud, const char *data, size_t n, int binary)
{
    Ctx *c = (Ctx *)ud;
    printf("RECV %zu %08lx%s\n", n, (unsigned long)crc32(0, (const Bytef *)data, (uInt)n), binary ? " binary" : "");
    fflush(stdout);
    if (n == 3 && !memcmp(data, "bye", 3)) { c->bye = 1; return 1; }
    return binary ? 1 : bof_ws_send_text(c->ws, data, n);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: ws_client <url> [--no-deflate] [--ca <pem>]\n"); return 2; }
    int flags = kBofWs_OfferDeflate;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--no-deflate")) flags = 0;
        else if (!strcmp(argv[i], "--ca") && i + 1 < argc) bof_ws_test_ca_file(argv[++i]);
    }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    char err[300];
    Ctx c = { 0 };
    c.ws = bof_ws_open(argv[1], flags, "bof_ws_test", err, sizeof err);
    if (!c.ws) { printf("FAIL %s\n", err); return 1; }
    printf("OPEN %s\n", bof_ws_deflate(c.ws) ? bof_ws_extensions(c.ws) : "-");
    fflush(stdout);
    for (;;) {
        if (!bof_ws_poll(c.ws, on_message, &c)) { printf("CLOSED %s\n", bof_ws_error(c.ws)); break; }
        if (c.bye) { bof_ws_close(c.ws, 2000); c.ws = NULL; printf("CLOSED by the client\n"); break; }
        Sleep(5);
    }
    if (c.ws) bof_ws_close(c.ws, 0);
    fflush(stdout);
    curl_global_cleanup();
    return 0;
}
