-- Power-on to the start of the game: title, new game, name "Ryu", message speed Fast, Save1.
-- Memory: title is map 68; $011F is 1 on the no-save file screen, 3 in name entry, 0 on the options
-- screen that follows it, 4 on the file menu; $500A is the message speed (1 Norm, 2 Fast);
-- $0E40 is 1 once the letter grid is open; $1040-$1042 the hero's name (210 153 149 = "Ryu"). The name-entry cursor is not in WRAM, so the
-- letters are a fixed key sequence (the screen confirms "Ryu"; the name bytes are checked below).
local function tap(b, n) for _ = 1, n or 1 do press(b, 3); frames(9) end end

wait_until(function() return map() == 0x68 end, 3000, "title screen")
for _ = 1, 100 do
  if rd8(0x011F) == 1 then break end
  press("Start", 3); frames(57)
end
check("new-game screen", rd8(0x011F) == 1)
frames(30); press("A", 3)
wait_until(function() return rd8(0x011F) == 3 end, 300, "name entry")
for _ = 1, 20 do                                   -- A on the portrait opens the letter grid ($0E40 = 1)
  if rd8(0x0E40) == 1 then break end
  frames(60); press("A", 3)
end
check("letter grid", rd8(0x0E40) == 1)
frames(30)
-- The Spanish translation's grid adds a row of accented letters and an n-tilde in the third row, which moves
-- y, u and End (Fin). Translations are told apart by the first dialogue byte in the loaded ROM ($8C:8000).
memory.usememorydomain("CARTROM")
local first_text = memory.read_u8(0x60000)
local spanish_grid = first_text == 196
-- French re-encodes some letters for its font (u is 84, not 149); its grid layout is the English one.
local u_code = first_text == 66 and 84 or 149
tap("Right", 7); tap("Down", 3); tap("A")          -- R
if spanish_grid then
  tap("Left", 7); tap("Down", 2); tap("A")         -- y (row 6, first column)
  tap("Up"); tap("Right"); tap("A")                -- u
  tap("Down", 3); tap("Left", 2); tap("A")         -- Fin (u is one column right of English, so two Lefts wrap)
else
  tap("Left", 3); tap("Down"); tap("A")            -- y
  tap("Left", 4); tap("A")                         -- u
  tap("Down", 3); tap("Left"); tap("A")            -- End
end
wait_until(function() return rd8(0x011F) == 0 end, 300, "options after the name")
frames(60)
tap("Left"); tap("A"); frames(20)                  -- Message Speed: Fast (A selects it)
check("message speed Fast", rd8(0x500A) == 2, "500A=" .. rd8(0x500A))
press("B", 3)
wait_until(function() return rd8(0x011F) == 4 end, 300, "file menu")
frames(30); press("A", 3)                          -- Game Start
wait_until(function() return rd8(0x011F) == 1 end, 300, "save list")
frames(30); press("A", 3)                          -- Save1
wait_until(function() return map() == 0x66 end, 600, "prologue")
check("hero named Ryu", rd8(0x1040) == 210 and rd8(0x1041) == 153 and rd8(0x1042) == u_code and rd8(0x1043) == 0,
      string.format("%d %d %d %d", rd8(0x1040), rd8(0x1041), rd8(0x1042), rd8(0x1043)))
check("Fast kept in game", rd8(0x500A) == 2)
