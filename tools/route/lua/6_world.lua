-- From the statue out of the shrine, across town to the house column, out of the south exit (map 00).
walk_to_map("Down", 0x01)
go("Down", 1, 120); go("Right", 5)
walk_to_map("Down", 0x00)
go("Down", 1, 120)                 -- off the town tile, or pacing back onto it re-enters Drogen
check("on the world map", map() == 0x00)
