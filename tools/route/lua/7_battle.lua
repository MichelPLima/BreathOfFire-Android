-- Pace west of Drogen until an encounter and win one with Fight (A: command, attack, target).
-- Level-1 Ryu can lose to three Fleas (and fleeing them failed 16 turns in a row, see run_away), so
-- every encounter is fought; a loss returns him to the shrine, then he walks out and tries again.
local function out_of_shrine()
  walk_to_map("Down", 0x01)
  go("Down", 1, 120); go("Right", 5)
  walk_to_map("Down", 0x00)
  go("Down", 1, 120)
end
for attempt = 1, 8 do
  local g = gold()
  walk_until_battle(5)
  local n = rd8(A_ENEMIES)
  if fight() then
    check("won a battle against " .. n .. " (encounter " .. attempt .. ")", gold() > g, "gold " .. gold())
    return
  else
    print("lost to " .. n .. " enemies; back at the shrine")
    out_of_shrine()
  end
end
error("FAIL no battle won in 8 encounters", 0)
