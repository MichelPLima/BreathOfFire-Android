-- Breath of Fire (USA) route helpers for the snesrecomp Lua bridge (docs/LUA_TCP.md).
-- Loaded once with `eval`; segments are `run` scripts that call these. Every wait is on game memory with
-- a frame cap; a cap or a failed check raises an error, which the driver reports as FAIL.

-- WRAM addresses, USA ROM (found by experiment; see tools/route/README.md)
A_MAP     = 0x0C8E   -- 16-bit map id
A_X, A_Y  = 0x0C94, 0x0C96   -- 16-bit pixels, 16 per tile
A_BOX     = 0x0E28   -- dialogue box open
A_MODE    = 0x1001   -- 4 in story cutscenes, 2 otherwise
A_BATTLE  = 0x0C89   -- 1 in battle
A_ENEMIES = 0x0F60   -- enemy count of the current encounter
A_STEPS   = 0x1090   -- steps since the last encounter
A_GOLD    = 0x5020   -- 16-bit
A_BATTLE_UI = 0x0F01 -- battle input state: 8 command bar, 2 end of turn (waits for A)
A_CURSOR  = 0x0F04   -- battle command cursor: 0 Fight, 1 AB, 2 RUN, 3 ST, 4-5 order
A_MENU    = 0x0C8A   -- 1 while the field menu is open

function rd8(a) return mainmemory.read_u8(a) end
function rd16(a) return mainmemory.read_u16_le(a) end
function map() return rd16(A_MAP) end
function pos() return rd16(A_X), rd16(A_Y) end
function gold() return rd16(A_GOLD) end
function in_battle() return rd8(A_BATTLE) == 1 end
-- $0C8A is 1 with the field menu open and 2 while a scene holds Ryu between its boxes.
function has_control() return rd8(A_MODE) == 2 and rd8(A_BOX) == 0 and rd8(A_BATTLE) == 0 and rd8(A_MENU) == 0 end

local function fail(msg) error("FAIL " .. msg, 0) end

function frames(n) for _ = 1, n do emu.frameadvance() end end

-- Hold buttons for n frames, then release for one.
function press(buttons, n)
  local t = {}
  for b in string.gmatch(buttons, "[^+]+") do t[b] = true end
  for _ = 1, (n or 3) do joypad.set(t, 1); emu.frameadvance() end
  emu.frameadvance()
end

function wait_until(cond, cap, what)
  for _ = 1, cap do
    if cond() then return end
    emu.frameadvance()
  end
  fail(what .. " (not reached in " .. cap .. " frames)")
end

-- Same condition for `hold` consecutive frames (control flickers between scene boxes).
function wait_stable(cond, hold, cap, what)
  local n = 0
  for _ = 1, cap do
    if cond() then n = n + 1; if n >= hold then return end else n = 0 end
    emu.frameadvance()
  end
  fail(what .. " (not stable in " .. cap .. " frames)")
end

function check(what, ok, detail)
  if not ok then fail(what .. (detail and (": " .. detail) or "")) end
  print("PASS " .. what)
end

local DIRS = { Left = {-1, 0}, Right = {1, 0}, Up = {0, -1}, Down = {0, 1} }

-- Walk n tiles (patience = frames without movement before failing, e.g. waiting for an NPC to clear).
-- Stops holding just before the last step lands so it does not start another.
-- Fails if blocked (no movement for 40 frames) or capped.
function go(dir, n, patience)
  local d = DIRS[dir]
  local x0, y0 = pos()
  local tx, ty = x0 + d[1] * 16 * n, y0 + d[2] * 16 * n
  local still, lx, ly, speed = 0, x0, y0, 1
  for _ = 1, 40 * n + 120 + (patience or 0) do
    local x, y = pos()
    if x == tx and y == ty then return end
    local left = math.abs(tx - x) + math.abs(ty - y)
    if left > speed then joypad.set({ [dir] = true }, 1) end
    emu.frameadvance()
    local nx, ny = pos()
    local moved = math.abs(nx - x) + math.abs(ny - y)
    if moved > 0 then still = 0; speed = math.max(speed, moved) else still = still + 1 end
    if still > (patience or 40) then fail(string.format("go %s %d blocked at %d,%d (target %d,%d)", dir, n, nx, ny, tx, ty)) end
  end
  fail(string.format("go %s %d capped", dir, n))
end

-- Hold `dir` until `reached(x, y)`. Movement here is free (not tile-locked) and NPCs can stand in the
-- way for a while, so only fail after `patience` frames without moving.
function walk_until(dir, reached, what, patience, cap)
  local still, lx, ly = 0, pos()
  for _ = 1, cap or 3000 do
    local x, y = pos()
    if reached(x, y) then return end
    joypad.set({ [dir] = true }, 1); emu.frameadvance()
    local nx, ny = pos()
    if nx == lx and ny == ly then still = still + 1 else still = 0 end
    lx, ly = nx, ny
    if still > (patience or 300) then fail(string.format("%s: blocked at %d,%d", what, nx, ny)) end
  end
  fail(what .. ": capped")
end

-- Turn to face a direction without stepping (only when that side is blocked).
function face(dir)
  local x, y = pos()
  press(dir, 2); frames(6)
  local nx, ny = pos()
  if nx ~= x or ny ~= y then fail("face " .. dir .. " stepped instead of turning") end
end

-- Hold a direction until the map id changes to `id`.
function walk_to_map(dir, id, cap)
  for _ = 1, cap or 600 do
    if map() == id then
      -- The id changes ~30 frames before the room loads; then $1001 drops to 0 while it fades in
      -- (measured at the shrine door). Wait for that fade (if this door has one), then for control.
      for _ = 1, 120 do if rd8(A_MODE) == 0 then break end emu.frameadvance() end
      wait_stable(has_control, 20, 600, "control on map " .. id)
      return
    end
    joypad.set({ [dir] = true }, 1); emu.frameadvance()
  end
  fail(string.format("walk %s to map %X (still on %X)", dir, id, map()))
end

-- Press `button` while a box is open; done once the box has stayed closed with control for 60 frames
-- (a conversation can close its box and reopen it, e.g. while the Dragon Lord writes the save).
function advance_until_closed(button, cap, what)
  local closed = 0
  for _ = 1, cap do
    if rd8(A_BOX) ~= 0 then
      closed = 0; press(button, 2); frames(20)
    else
      closed = has_control() and closed + 1 or 0
      if closed >= 60 then return end
      emu.frameadvance()
    end
  end
  fail(what .. ": box still open")
end

-- Ordinary conversation: A opens it, B advances (A would reopen it), until the box closes.
function talk(cap)
  press("A", 3)
  wait_until(function() return rd8(A_BOX) ~= 0 end, 300, "talk: box opened")   -- the Dragon Lord animates ~118 frames first
  advance_until_closed("B", cap or 3000, "talk")
end

-- Story scene: scene boxes advance with A only. Press A until `done()` holds, then until control returns.
function scene(done, cap, what)
  for _ = 1, (cap or 60000) / 40 do
    if done() and has_control() then wait_stable(has_control, 30, 300, what); return end
    if rd8(A_BOX) ~= 0 then press("A", 2); frames(37) else frames(40) end
  end
  fail(what)
end

-- Pace left/right (n tiles each way) until an encounter starts.
function walk_until_battle(n, cap)
  local m = map()
  for _ = 1, cap or 40 do
    for _, dir in ipairs({ "Left", "Right" }) do
      for _ = 1, n do
        if in_battle() then return end
        pcall_free_go(dir, 20)
        if map() ~= m and not in_battle() then fail(string.format("left map %X while pacing", m)) end
      end
    end
  end
  fail("no encounter")
end

-- Move the battle command cursor to `want` (0 Fight, 2 RUN).
function cursor_to(want)
  for _ = 1, 8 do
    local c = rd8(A_CURSOR)
    if c == want then return end
    press(c < want and "Right" or "Left", 2); frames(8)
  end
  fail("battle: cursor did not reach " .. want)
end

-- Fight with A (command, attack, target) until the battle ends. Returns true if won.
function fight(cap)
  local m = map()
  for _ = 1, (cap or 20000) / 30 do
    if not in_battle() then
      for _ = 1, 60 do   -- result boxes ("7 EP and 10 GP acquired") and, after a loss, the shrine
        if map() ~= m then   -- lost: the Dragon Lord greets Ryu at the last shrine
          wait_until(function() return rd8(A_BOX) ~= 0 end, 900, "battle: shrine greeting")
          advance_until_closed("A", 6000, "battle: shrine greeting")
          return false
        end
        if has_control() then return true end
        if rd8(A_BOX) ~= 0 then press("A", 2) end
        frames(20)
      end
      fail("battle: no control after the fight")
    end
    if rd8(A_BATTLE_UI) == 8 then        -- command bar: the cursor can remember an earlier command
      frames(10); cursor_to(0); press("A", 2); frames(20)
    else
      press("A", 2); frames(27)          -- attack, target, end of turn
    end
  end
  fail("battle did not end")
end

-- Walk until something blocks the way (an NPC, a statue, a wall). Returns tiles moved.
function go_until_blocked(dir, max, first_patience)
  local x0, y0 = pos()
  for _ = 1, max or 20 do
    local x, y = pos()
    local ok = pcall_free_go(dir, _ == 1 and (first_patience or 120) or 20)
    if not ok then break end
  end
  local x, y = pos()
  return (math.abs(x - x0) + math.abs(y - y0)) // 16
end

-- One tile in `dir`, false (without failing) if blocked for 20 frames.
function pcall_free_go(dir, patience)
  local d = DIRS[dir]
  local x0, y0 = pos()
  local tx, ty = x0 + d[1] * 16, y0 + d[2] * 16
  local still, speed = 0, 1
  for _ = 1, 160 + (patience or 20) do
    local x, y = pos()
    if x == tx and y == ty then return true end
    if math.abs(tx - x) + math.abs(ty - y) > speed then joypad.set({ [dir] = true }, 1) end
    emu.frameadvance()
    local nx, ny = pos()
    local moved = math.abs(nx - x) + math.abs(ny - y)
    if moved > 0 then still = 0; speed = math.max(speed, moved) else still = still + 1 end
    if still > (patience or 20) and nx == x0 and ny == y0 then return false end
  end
  return false
end

-- Conversation that must advance with A (Yes/No prompts take B as "No"): A until the box closes.
function talk_a(cap)
  press("A", 3)
  wait_until(function() return rd8(A_BOX) ~= 0 end, 300, "talk_a: box opened")
  advance_until_closed("A", cap or 6000, "talk_a")
end

-- Open the field menu (Select) and wait for it.
function open_menu()
  press("Select", 2)
  wait_until(function() return rd8(A_MENU) == 1 end, 120, "menu opened")
  frames(30)
end

function diag()
  local x, y = pos()
  return string.format("map=%X pos=%d,%d box=%d mode=%d battle=%d menu=%d enemies=%d gold=%d",
    map(), x, y, rd8(A_BOX), rd8(A_MODE), rd8(A_BATTLE), rd8(A_MENU), rd8(A_ENEMIES), gold())
end

-- Command bar: Fight, AB, RUN, ST, order, order. Choose RUN at every command bar. Verified mechanically
-- (cursor, end-of-turn A); fleeing three Fleas at level 1 failed 16 turns in a row, so the route fights. (fleeing can fail and
-- the enemies get a turn). True if the battle ended on the same map, false after a loss.
function run_away(cap)
  local m = map()
  for _ = 1, cap or 6000 do
    if not in_battle() then
      if map() ~= m then return false end
      wait_stable(has_control, 30, 900, "battle: after running")
      return true
    end
    if rd8(A_BATTLE_UI) == 2 then
      frames(10); press("A", 2); frames(10)
    elseif rd8(A_BATTLE_UI) == 8 then
      frames(10)
      cursor_to(2); press("A", 2); frames(30)
    else
      emu.frameadvance()
    end
  end
  fail("battle: could not run")
end
