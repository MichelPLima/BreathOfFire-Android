-- Field menu: Select opens the status screen, A the command bar. Open the item list, the third entry
-- and OP (options), backing out with B, then close it.
local function back() press("B", 2); frames(40) end
open_menu()
check("menu open", rd8(A_MENU) == 1)
press("A", 2); frames(40)            -- command bar
press("A", 2); frames(60); back()    -- item list
press("Right", 2); frames(10); press("Right", 2); frames(10)
press("A", 2); frames(60); back()    -- third entry
for _ = 1, 4 do press("Right", 2); frames(10) end
press("A", 2); frames(60); back()    -- OP
for _ = 1, 6 do
  if rd8(A_MENU) == 0 then break end
  back()
end
wait_stable(has_control, 10, 300, "control after the menu")
check("menu closed", rd8(A_MENU) == 0)
