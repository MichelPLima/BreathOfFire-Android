-- More battles, for lag measurement (milestone 6): from the world map west of Drogen, fight encounters
-- until ten are won. A loss sends Ryu to the shrine; he walks back out and carries on. Each won battle
-- also exercises the result boxes and, as Ryu levels, the level-up boxes.
local function out_of_shrine()
  walk_to_map("Down", 0x01)
  go("Down", 1, 120); go("Right", 5)
  walk_to_map("Down", 0x00)
  go("Down", 1, 120)
end
local want, won, lost = 10, 0, 0
for _ = 1, 30 do
  if won >= want then break end
  if map() ~= 0x00 then out_of_shrine() end
  local g, n = gold(), nil
  walk_until_battle(5)
  n = rd8(A_ENEMIES)
  if fight() then
    won = won + 1
    print(string.format("battle %d won against %d (gold %d -> %d)", won, n, g, gold()))
  else
    lost = lost + 1
    print(string.format("lost to %d enemies; back at the shrine", n))
  end
end
check("won " .. want .. " battles", won >= want, "won " .. won .. ", lost " .. lost)
