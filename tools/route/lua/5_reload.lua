-- Console reset, then load Save1: Start until the file menu ($011F = 4; the title is map 68),
-- A (Game Start) to the save list ($011F = 1), A (Save1). The Dragon Lord then greets Ryu.
local g, flags = gold(), rd8(0x5480)
client.reboot_core(); emu.frameadvance()
for _ = 1, 60 do
  if rd8(0x011F) == 4 then break end
  press("Start", 3); frames(57)
end
check("file menu after reset", rd8(0x011F) == 4)
frames(20); press("A", 3)
wait_until(function() return rd8(0x011F) == 1 end, 300, "save list")
frames(20); press("A", 3)
wait_until(function() return map() == 0x19 end, 600, "Save1 loads into the shrine")
wait_until(function() return rd8(A_BOX) ~= 0 end, 600, "Dragon Lord greeting")
advance_until_closed("A", 6000, "Dragon Lord greeting")
check("loaded Save1 with the same gold and flags", gold() == g and rd8(0x5480) == flags,
      string.format("gold %d/%d flags %02X/%02X", gold(), g, rd8(0x5480), flags))
