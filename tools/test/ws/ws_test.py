"""Scenario tests for src/bof_ws.c (the Archipelago WebSocket client) against Python websockets servers.

    python tools/test/ws/ws_test.py <ws_client.exe> [--tls-dir <dir with openssl>]

Build the client with `cmake --build <build dir> --target bof_ws_test`. Use the Python that runs Archipelago's
MultiServer (websockets 13.x for Archipelago 0.6.8) so the server side is the same library. Every server binds
127.0.0.1 only. For wss:// the script makes a throwaway CA and certificate with openssl in a temporary folder and
hands the CA to the client (bof_ws_test_ca_file); nothing is installed in Windows' certificate store.

Each scenario sends the client: a small JSON text, 200 small messages back to back, a 6 MB compressible text (a big
DataPackage), 300 KB that does not compress, a text in 7 fragments, non-ASCII text, a binary message, and a ping;
the client echoes every text, and each echo must come back byte for byte. Then either the client closes (the
server must see code 1000) or the server closes (the client must report the server's code).
"""
import asyncio
import base64
import json
import os
import random
import shutil
import ssl
import subprocess
import sys
import tempfile

import websockets
from websockets.extensions.permessage_deflate import PerMessageDeflate, ServerPerMessageDeflateFactory

# Count the client's data frames and how many came compressed (RSV1), as the server's extension decodes them.
SEEN = {"frames": 0, "rsv1": 0}
_decode = PerMessageDeflate.decode


def _counting_decode(self, frame, *, max_size=None):
    if frame.opcode in (1, 2):
        SEEN["frames"] += 1
        SEEN["rsv1"] += bool(frame.rsv1)
    return _decode(self, frame, max_size=max_size)


PerMessageDeflate.decode = _counting_decode

AP_FACTORY = dict(server_max_window_bits=11, client_max_window_bits=11, compress_settings={"memLevel": 4})


def payloads():
    rnd = random.Random(7692)
    small = json.dumps([{"cmd": "RoomInfo", "password": False, "games": ["Breath of Fire"], "seed_name": "x" * 20}])
    items = [{"item": rnd.randrange(1 << 30), "location": rnd.randrange(1 << 30), "player": rnd.randrange(16),
              "flags": rnd.randrange(8), "class": "NetworkItem"} for _ in range(60000)]
    big = json.dumps([{"cmd": "DataPackage", "data": {"games": {"x": {"item_name_to_id": items}}}}])
    noise = base64.b64encode(rnd.randbytes(225000)).decode()
    frags = ["[{\"cmd\":\"Print", "JSON\",\"data\":[{\"text\":\"", "frag", "mented ", "message ", "é😀", "\"}]}]"]
    unicode = json.dumps([{"cmd": "PrintJSON", "data": [{"text": "Ryū — 竜 — 🐉 " * 50}]}], ensure_ascii=False)
    return small, big, noise, frags, unicode


async def expect_echo(ws, sent, label):
    got = await asyncio.wait_for(ws.recv(), 30)
    if got != sent:
        raise AssertionError(f"{label}: echo differs ({len(got)} vs {len(sent)} chars)")


async def exercise(ws, client_closes):
    small, big, noise, frags, unicode = payloads()
    await ws.send(small); await expect_echo(ws, small, "small")
    many = [json.dumps([{"cmd": "LocationChecks", "locations": [i, i + 1, i + 2]}]) for i in range(200)]
    for m in many:
        await ws.send(m)
    for i, m in enumerate(many):
        await expect_echo(ws, m, f"many[{i}]")
    await ws.send(big); await expect_echo(ws, big, "big")
    await ws.send(noise); await expect_echo(ws, noise, "noise")
    await ws.send(iter(frags)); await expect_echo(ws, "".join(frags), "fragmented")
    await ws.send(unicode); await expect_echo(ws, unicode, "unicode")
    await ws.send(b"\x00\x01binary\xff")          # not echoed: the next text must still come through
    await ws.send(small); await expect_echo(ws, small, "after binary")
    pong = await ws.ping(b"bof-ping")
    await asyncio.wait_for(pong, 10)
    if client_closes:
        await ws.send("bye")
        await asyncio.wait_for(ws.wait_closed(), 10)
        if ws.close_code != 1000:
            raise AssertionError(f"client close code {ws.close_code}")
        return "client closed with 1000"
    await ws.close(code=1001, reason="server going away")
    return f"server closed, client echoed {ws.close_code}"


async def run(name, client, url, serve_kw, client_args, client_closes, ssl_ctx=None, want_deflate=True):
    result = {}
    SEEN.update(frames=0, rsv1=0)

    async def handler(ws, *_):
        try:
            exts = [type(e).__name__ + repr(vars(e)) for e in ws.extensions]
            result["server_extensions"] = exts
            result["request_extensions"] = ws.request_headers.get("Sec-WebSocket-Extensions")
            result["outcome"] = await exercise(ws, client_closes)
        except Exception as e:  # noqa: BLE001
            result["error"] = repr(e)

    async with websockets.serve(handler, "127.0.0.1", 0, max_size=None, ssl=ssl_ctx, **serve_kw) as server:
        port = server.sockets[0].getsockname()[1]
        proc = await asyncio.create_subprocess_exec(client, url.format(port=port), *client_args,
                                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        out, _ = await asyncio.wait_for(proc.communicate(), 120)
    lines = out.decode(errors="replace").splitlines()
    opened = next((line for line in lines if line.startswith(("OPEN", "FAIL"))), "?")
    closed = next((line for line in lines if line.startswith("CLOSED")), "?")
    recvs = sum(1 for line in lines if line.startswith("RECV"))
    ok = "error" not in result and opened.startswith("OPEN") and (opened != "OPEN -") == want_deflate
    if want_deflate:   # with the extension, every text the client sends is compressed
        ok = ok and SEEN["frames"] > 0 and SEEN["rsv1"] == SEEN["frames"]
    if not client_closes:
        ok = ok and "1001" in closed
    print(f"{'PASS' if ok else 'FAIL'} {name}")
    print(f"     client: {opened} | {recvs} messages | {closed}")
    print(f"     server: offer={result.get('request_extensions')} negotiated={result.get('server_extensions')}")
    print(f"     client frames compressed (RSV1): {SEEN['rsv1']}/{SEEN['frames']}"
          f" | {result.get('outcome', result.get('error'))}")
    return ok


def make_tls(folder):
    ossl = shutil.which("openssl")
    if not ossl:
        return None, None

    def run_ssl(*a):
        subprocess.run([ossl, *a], cwd=folder, check=True, capture_output=True)
    run_ssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.pem", "-days", "2",
            "-subj", "/CN=bof_ws_test CA", "-addext", "basicConstraints=critical,CA:TRUE",
            "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    run_ssl("req", "-newkey", "rsa:2048", "-nodes", "-keyout", "srv.key", "-out", "srv.csr", "-subj", "/CN=127.0.0.1")
    with open(os.path.join(folder, "ext.cnf"), "w") as f:
        f.write("subjectAltName=IP:127.0.0.1,DNS:localhost\nextendedKeyUsage=serverAuth\n")
    run_ssl("x509", "-req", "-in", "srv.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial",
            "-out", "srv.pem", "-days", "2", "-extfile", "ext.cnf")
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(os.path.join(folder, "srv.pem"), os.path.join(folder, "srv.key"))
    return ctx, os.path.join(folder, "ca.pem")


async def main():
    client = os.path.abspath(sys.argv[1])
    ap = dict(extensions=[ServerPerMessageDeflateFactory(**AP_FACTORY)])
    ok = True
    ok &= await run("Archipelago's server settings (window 11/11, memLevel 4), client closes", client,
                    "ws://127.0.0.1:{port}", ap, [], True)
    ok &= await run("Archipelago's server settings, server closes (1001)", client, "ws://127.0.0.1:{port}", ap, [],
                    False)
    ok &= await run("server refuses compression (compression=None)", client, "ws://127.0.0.1:{port}",
                    dict(compression=None), [], True, want_deflate=False)
    ok &= await run("client does not offer (--no-deflate)", client, "ws://127.0.0.1:{port}", ap, ["--no-deflate"],
                    True, want_deflate=False)
    ok &= await run("no context takeover both ways", client, "ws://127.0.0.1:{port}",
                    dict(extensions=[ServerPerMessageDeflateFactory(server_no_context_takeover=True,
                                                                    client_no_context_takeover=True)]), [], True)
    ok &= await run("window bits 9/9", client, "ws://127.0.0.1:{port}",
                    dict(extensions=[ServerPerMessageDeflateFactory(server_max_window_bits=9,
                                                                    client_max_window_bits=9)]), [], True)
    ok &= await run("websockets' default deflate", client, "ws://127.0.0.1:{port}", dict(compression="deflate"), [],
                    True)
    with tempfile.TemporaryDirectory() as tls_dir:
        ctx, ca = make_tls(tls_dir)
        if ctx:
            ok &= await run("wss:// (Schannel, local test CA), Archipelago's settings", client,
                            "wss://127.0.0.1:{port}", ap, ["--ca", ca], True, ssl_ctx=ctx)
            ok &= await run("wss://, server refuses compression", client, "wss://127.0.0.1:{port}",
                            dict(compression=None), ["--ca", ca], True, ssl_ctx=ctx, want_deflate=False)
        else:
            print("SKIP wss:// (no openssl)")
    print("ALL PASS" if ok else "SOME FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
