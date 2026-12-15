#!/usr/bin/env python3
"""Run Breath of Fire route segments through the snesrecomp Lua bridge.

usage: luaroute.py --exe build-lua/BreathOfFireSNESRecomp.exe --rom ROM --data DIR
                   [--state CHECKPOINT.sav] [--port 4380] seg_a.lua [seg_b.lua ...]

Starts the Lua-enabled build headless, unpaced and silent, paused at frame 0 (optionally from a
save state), loads bof.lua, then runs each segment as a `run` coroutine. Prints the segments'
PASS lines and one summary line; exits 1 on the first FAIL.
"""
import argparse, os, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[2] / "snesrecomp" / "tools"))
from lua_tcp import LuaClient  # noqa: E402


def connect(port, proc, timeout=30):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise SystemExit("game exited before the Lua bridge came up (see its log)")
        try:
            return LuaClient(port=port)
        except OSError:
            time.sleep(0.1)
    raise SystemExit("Lua bridge did not come up")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", required=True)
    ap.add_argument("--rom", required=True)
    ap.add_argument("--data", required=True)
    ap.add_argument("--state")
    ap.add_argument("--port", type=int, default=4380)
    ap.add_argument("--checkpoints", help="directory: save a state named after each passing segment")
    ap.add_argument("--timeout", type=float, default=600, help="wall-clock seconds per segment")
    ap.add_argument("segments", nargs="+")
    a = ap.parse_args()

    os.makedirs(a.data, exist_ok=True)
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
               SNESRECOMP_LUA_PORT=str(a.port), SNESRECOMP_LUA_PAUSED="1")
    cmd = [str(Path(a.exe).resolve()), "--no-launcher", "--rom", a.rom, "--data-dir", a.data, "--unpaced"]
    if a.state:
        cmd += ["--load-state", a.state]
    log = open(os.path.join(a.data, "game.log"), "w")
    proc = subprocess.Popen(cmd, env=env, stdout=log, stderr=subprocess.STDOUT)
    t0, ok = time.monotonic(), True
    try:
        with connect(a.port, proc) as c:
            c.eval((HERE / "bof.lua").read_text(encoding="utf-8"))
            for seg in a.segments:
                name = Path(seg).stem
                start = c.command("status")["frame"]
                r = c.run(Path(seg).read_text(encoding="utf-8"))
                if r.get("output"):   # output printed before this reply is drained into it
                    sys.stdout.write("".join(f"  {name}: {l}\n" for l in r["output"].splitlines()))
                deadline = time.monotonic() + a.timeout
                while True:
                    st = c.command("status")
                    out = st.get("output", "")
                    if out:
                        sys.stdout.write("".join(f"  {name}: {l}\n" for l in out.splitlines()))
                    if st["error"]:
                        print(f"FAIL {name}: {st['error']} (frame {st['frame']})")
                        print("  state: " + c.eval("return diag()")["values"][0])
                        ok = False
                        break
                    if not st["running"]:
                        print(f"done {name}: {int(st['frame']) - int(start)} frames")
                        if a.checkpoints:
                            os.makedirs(a.checkpoints, exist_ok=True)
                            path = str(Path(a.checkpoints, name + ".sav").resolve()).replace("\\", "/")
                            c.run(f'savestate.save("{path}"); emu.frameadvance()')
                            while c.command("status")["running"]:
                                time.sleep(0.02)
                            if not os.path.exists(path):
                                print(f"FAIL {name}: checkpoint not written"); ok = False
                        break
                    if time.monotonic() > deadline:
                        print(f"FAIL {name}: wall-clock timeout")
                        ok = False
                        break
                    time.sleep(0.05)
                if not ok:
                    break
            if ok:   # clean quit: the host writes the battery save
                c.run("client.exit(); emu.frameadvance()")
                try:
                    proc.wait(timeout=30)
                    print(f"exit: host quit with code {proc.returncode}")
                except subprocess.TimeoutExpired:
                    print("FAIL exit: host did not quit"); ok = False
    finally:
        if proc.poll() is None:
            proc.kill()
        log.close()
    print(f"{'PASS' if ok else 'FAIL'} route ({time.monotonic() - t0:.1f}s)")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
