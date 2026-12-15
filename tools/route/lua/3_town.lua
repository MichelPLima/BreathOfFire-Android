-- Out to ruined Drogen (map 01), across to the Dragon Shrine (map 19), the dome in the lower left.
go("Left", 1)
walk_to_map("Down", 0x01)
go("Down", 3, 120); go("Left", 3); go("Down", 1); go("Left", 2)
walk_to_map("Up", 0x19)
check("in the Dragon Shrine", map() == 0x19)
