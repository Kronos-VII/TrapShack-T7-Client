-- Pages opened during a match, such as the pause menu and the classes, in the
-- same red and with the same titles as the main menus.
--
-- UI scripts run twice per match, and the game may still show a page from the
-- first run.
if not game or not game.showmenuscene then
  return
end

local pages = setmetatable({}, { __mode = "k" })
local shown = nil

-- There is no moving picture during a match, this only colors the page.
local function update()
  local open = false
  for menu in next, pages do
    local ok, parent = pcall(menu.getParent, menu)
    if ok and parent then
      open = true
    else
      pages[menu] = nil
    end
  end
  if open ~= shown then
    shown = open
    game.showmenuscene("", open)
  end
end
update()

if not Engine.DvarBool(nil, "trapshack_menuLook") then
  return
end

local titles = require("page_titles")

local function watch(menu)
  local ok, isPage = pcall(titles.style, menu)
  if not ok then
    print("TrapShack look: " .. tostring(isPage))
    return
  end
  if isPage then
    pages[menu] = true
    LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
      pages[menu] = nil
      update()
    end)
  end
end

for controller = 0, Engine.GetMaxLocalControllers() - 1 do
  local root = LUI.roots["UIRoot" .. controller]
  if root and not root.trapshackPages then
    root.trapshackPages = true
    local addElement = root.addElement
    root.addElement = function(self, element, ...)
      if element and element.menuName and element.menuName ~= "HUD" and element.menuName ~= "Loading" then
        watch(element)
      end
      local result = addElement(self, element, ...)
      update()
      return result
    end
  end
end
