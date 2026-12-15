-- The chest sits above the chief and the old woman; it is one tile higher than it looks.
go("Left", 1); go("Up", 4); go("Right", 1)
face("Up")
local g = gold()
press("A", 3)
wait_until(function() return rd8(A_BOX) ~= 0 end, 120, "chest message")
for _ = 1, 20 do if rd8(A_BOX) == 0 then break end press("B", 2); frames(30) end
wait_stable(has_control, 10, 300, "control after the chest")
check("chest gives 300 GP", gold() == g + 300, "gold " .. gold())
check("chest flags", (rd8(0x5420) & 1) == 1 and (rd8(0x5480) & 8) == 8)
