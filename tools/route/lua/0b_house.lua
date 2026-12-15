-- Prologue (map 66, boxes advance with A) to the bedroom (map 6), the wake-up, the fire scene in the
-- upper hall, and down the stairs to the chief's house (map 5): ends where 1_sara starts.
for _ = 1, 9000 do
  if map() == 6 then break end
  if rd8(A_BOX) ~= 0 then press("A", 2); frames(18) else emu.frameadvance() end
end
check("bedroom", map() == 6)
wait_until(function() return rd8(A_BOX) ~= 0 end, 900, "wake-up box")
advance_until_closed("A", 3000, "wake-up")
go("Right", 2, 300)                                 -- out of bed (he cannot move for a moment)
walk_until("Up", function(_, y) return y <= 12588 end, "up through the gap")
-- The woman walks ahead along the upper hall; the fire scene starts when Ryu reaches her.
for _ = 1, 900 do
  if rd8(A_BOX) ~= 0 then break end
  joypad.set({ Left = true }, 1); emu.frameadvance()
end
check("fire scene", rd8(A_BOX) ~= 0)
advance_until_closed("A", 3000, "fire scene")
-- Its second box opens after ~300 frames in which Ryu looks free but cannot move.
wait_until(function() return rd8(A_BOX) ~= 0 end, 900, "fire scene, second box")
advance_until_closed("A", 3000, "fire scene, second box")
walk_until("Left",  function(x) return x <= 2200 end, "upper hall")
walk_until("Down",  function(_, y) return y >= 12604 end, "corridor")
walk_until("Left",  function(x) return x <= 2152 end, "corridor")
walk_until("Down",  function(_, y) return y >= 12648 end, "to the stairs")
walk_to_map("Right", 5)
go("Down", 3); go("Right", 6)
local x, y = pos()
check("chief's house, start of 1_sara", map() == 5 and x == 1480 and y == 12732, x .. "," .. y)
