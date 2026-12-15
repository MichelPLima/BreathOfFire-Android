-- Walk up to the Dragon Lord and record the journey (Yes is the default answer).
local n = go_until_blocked("Up", 10)
check("reached the statue", n >= 3, n .. " tiles")
talk_a()
check("talked to the Dragon Lord", (rd8(0x5480) & 2) == 2)
