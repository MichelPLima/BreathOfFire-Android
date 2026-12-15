-- From checkpoint 1 (foot of the stairs, chief's house 1F). The girl at the lower left of the group
-- steps aside after talking; talking to Sara behind her starts the stone scene, which ends with the
-- chief's 300 GP chest in the chief's house (map 1BE).
check("start in the chief's house 1F", map() == 0x05, string.format("map %X", map()))
go("Right", 2)
face("Down")
talk()                              -- "This building is safe from the flames..."
go("Down", 1, 600)                  -- her old spot, once she has walked off
face("Right")
press("A", 3)                       -- Sara: "Our faith is in SARA..." (ordinary lines, then the scene)
scene(function() return map() == 0x1BE and (rd8(0x5484) & 0x80) ~= 0 end, 60000, "scene to the chief's chest")
check("chest appeared in the chief's house", map() == 0x1BE)
