-- The TrapShack menus: moving backgrounds, buttons, headings and hints.
-- Loaded after the scripts that add buttons, so that it sees all of them.
if not CoD.isFrontend or not CoD.LobbyButtons or not game or not game.showmenuscene then
  return
end

local FONT = "fonts/RefrigeratorDeluxe-Regular.ttf"
local RED = { 0.898, 0.035, 0.078 }
local WHITE = { 0.95, 0.95, 0.95 }
local GREY = { 0.75, 0.75, 0.76 }
local FOCUS_TIME = 160
local LINEAR = CoD.TweenType.Linear

local function picture(name)
  return RegisterImage("trapshack_ui_" .. name)
end

-- Where the approved artwork has its buttons, in units of 1280 x 720.
local LAYOUTS = {
  main = { left = 28, top = 252, width = 302, pitch = 48.6, text = 27, bottom = 640 },
  zombies = { left = 47, top = 246, width = 288, pitch = 44.2, text = 24, bottom = 640 },
  multiplayer = {
    left = 40,
    top = 311,
    width = 330,
    pitch = 45.6,
    text = 24,
    bottom = 640,
    logo = { 96, 78, 632, 362 },
  },
  campaign = {
    left = 73,
    top = 378,
    width = 314,
    pitch = 39.6,
    text = 22,
    bottom = 640,
    logo = { 92, 78, 628, 362 },
  },
  -- Private lobbies have more buttons and no big logo.
  lobby = { left = 40, top = 156, width = 300, pitch = 42, text = 23, bottom = 640 },
}

local ICONS = {
  { "zombie", "skull" },
  { "btnzm", "skull" },
  { "btnmp", "three" },
  { "multiplayer", "three" },
  { "btncp", "soldier" },
  { "campaign", "soldier" },
  { "mods", "mods" },
  { "workshop", "workshop" },
  { "quit", "power" },
  { "option", "gear" },
  { "setting", "gear" },
  { "theater", "film" },
  { "barracks", "ranks" },
  { "leaderboard", "chart" },
  { "megachew", "flask" },
  { "factory", "flask" },
  { "gobblegum", "gums" },
  { "bubblegum", "gums" },
  { "weaponbuild", "gun" },
  { "cac", "gun" },
  { "class", "gun" },
  { "loadout", "gun" },
  { "specialist", "soldier" },
  { "character", "soldier" },
  { "scorestreak", "aim" },
  { "solo", "skull" },
  { "custom", "lock" },
  { "party", "people" },
  { "ready", "people" },
  { "public", "people" },
  { "resume", "play" },
  { "start", "play" },
  { "play", "play" },
  { "new", "aim" },
  { "map", "list" },
  { "mission", "list" },
  { "difficulty", "ranks" },
  { "intel", "chart" },
  { "store", "ranks" },
  { "blackmarket", "ranks" },
  { "bonus", "aim" },
  { "bot", "people" },
  { "setup", "gear" },
}

local function iconFor(id)
  local name = string.lower(tostring(id or ""))
  for _, entry in ipairs(ICONS) do
    if string.find(name, entry[1], 1, true) then
      return entry[2]
    end
  end
  return "aim"
end

local current = { scene = "main", layout = LAYOUTS.main, rows = 7, name = "" }
local styled = setmetatable({}, { __mode = "k" })

-- Buttons -------------------------------------------------------------------

local function pitchFor(layout, rows)
  return math.min(layout.pitch, (layout.bottom - layout.top) / math.max(rows, 1))
end

local function newImage(parent, name, alpha)
  local element = LUI.UIImage.new()
  element:setImage(picture(name))
  element:setMaterial(LUI.UIImage.GetCachedMaterial("ui_normal"))
  element:setAlpha(alpha or 1)
  parent:addElement(element)
  return element
end

local function newText(parent, font, color)
  local element = LUI.UIText.new()
  element:setTTF(font)
  element:setRGB(color[1], color[2], color[3])
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_LEFT)
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_TOP)
  parent:addElement(element)
  return element
end

-- The art has 20 pixels of glow around a body of 626 x 88.
local function placePanel(element, width, height)
  local x, y = width * 20 / 626, height * 20 / 88
  element:setLeftRight(true, false, -x, width + x)
  element:setTopBottom(true, false, -y, height + y)
end

local function placeButton(self)
  local layout = current.layout
  local pitch = pitchFor(layout, current.rows)
  local height, width = pitch - 4, layout.width
  local size = math.min(layout.text, height * 0.66)
  local icon = height * 0.7
  self:setLeftRight(true, false, 0, width)
  self:setTopBottom(true, false, 0, height)
  placePanel(self.tsPanel, width, height)
  placePanel(self.tsFocus, width, height)
  self.tsIcon:setLeftRight(true, false, 37 - icon / 2, 37 + icon / 2)
  self.tsIcon:setTopBottom(true, false, (height - icon) / 2, (height + icon) / 2)
  self.tsLabel:setLeftRight(true, false, 80, width - 20)
  self.tsLabel:setTopBottom(true, false, (height - size) / 2, (height + size) / 2)
end

local function fade(element, alpha, time)
  element:completeAnimation()
  if time > 0 then
    element:beginAnimation("keyframe", time, false, false, LINEAR)
  end
  element:setAlpha(alpha)
end

local function showFocus(self, focused, time)
  local alpha = self.tsDisabled and 0.4 or 1
  fade(self.tsFocus, focused and alpha or 0, time)
  fade(self.tsPanel, focused and 0 or 1, time)
  self.tsLabel:setAlpha(alpha)
  self.tsIcon:setAlpha(alpha)
end

-- The same look in every state, whatever the game calls it.
local function clipsFor(self)
  local function clip(focused, time)
    return function()
      self:setupElementClipCounter(0)
      showFocus(self, focused, time)
    end
  end
  local clips = {
    DefaultClip = clip(false, 0),
    Focus = clip(true, 0),
    GainFocus = clip(true, FOCUS_TIME),
    LoseFocus = clip(false, FOCUS_TIME),
  }
  return setmetatable({}, {
    __index = function()
      return clips
    end,
  })
end

local function styleButton(self)
  local child = self:getFirstChild()
  while child do
    child:setAlpha(0)
    -- The game makes a button as wide as its text.
    if child.id == "LUIText" then
      child.setText = function() end
    end
    child = child:getNextSibling()
  end
  self.tsPanel = newImage(self, "button")
  self.tsFocus = newImage(self, "button_focus", 0)
  self.tsIcon = newImage(self, "icon_aim")
  self.tsLabel = newText(self, FONT, WHITE)
  self.clipsPerState = clipsFor(self)
  placeButton(self)

  self:linkToElementModel(self, "displayText", true, function(model)
    local value = Engine.GetModelValue(model)
    if value then
      self.tsLabel:setText(Engine.Localize(value))
    end
  end)
  self:linkToElementModel(self, "customId", true, function(model)
    local icon = iconFor(Engine.GetModelValue(model))
    self.tsIcon:setImage(picture("icon_" .. icon))
    if icon == "three" then
      self.tsIcon:setRGB(RED[1], RED[2], RED[3])
    else
      self.tsIcon:setRGB(WHITE[1], WHITE[2], WHITE[3])
    end
  end)
  self:linkToElementModel(self, "disabled", true, function(model)
    self.tsDisabled = Engine.GetModelValue(model) == true
    showFocus(self, self:isInFocus(), 0)
  end)
  styled[self] = true
end

local newButton = CoD.FE_List1ButtonLarge_PH.new
CoD.FE_List1ButtonLarge_PH.new = function(menu, controller)
  local self = newButton(menu, controller)
  if menu and menu.menuName == "Lobby" then
    styleButton(self)
  end
  return self
end

-- Which buttons ---------------------------------------------------------------

CoD.LobbyButtons.TRAPSHACK_OPTIONS = {
  stringRef = "MENU_OPTIONS_CAPS",
  action = function(self, element, controller, param, menu)
    OpenPopup(menu, "StartMenu_Main", controller)
  end,
  customId = "btnOptions",
}

local function optionsButton()
  local button = CoD.LobbyButtons.TRAPSHACK_OPTIONS
  return {
    optionDisplay = button.stringRef,
    action = button.action,
    customId = button.customId,
    isLargeButton = false,
    isLastButtonInGroup = false,
    disabled = false,
    selected = false,
  }
end

local MAIN_ORDER = { "btnZM", "btnMP", "btnCP", "btnMods", "btnWorkshop", "btnOptions", "btnQuit" }

-- Not part of this menu: the client has no store, and playing offline needs no
-- lobby of its own. Bonus modes are with the campaign.
local MAIN_WITHOUT = { "btnSteamStore", "btnStore", "btnPlayLocal", "btnBonusModes" }

local function orderMain(buttons)
  for index = #buttons, 1, -1 do
    for _, id in ipairs(MAIN_WITHOUT) do
      if buttons[index].customId == id then
        table.remove(buttons, index)
        break
      end
    end
  end
  local function rank(button)
    for index, id in ipairs(MAIN_ORDER) do
      if string.find(string.lower(tostring(button.customId)), string.lower(id), 1, true) == 1 then
        return index
      end
    end
    -- Whatever else there is goes above Quit.
    return #MAIN_ORDER - 0.5
  end
  local ranked = {}
  for index, button in ipairs(buttons) do
    ranked[index] = { button = button, rank = rank(button), index = index }
  end
  table.sort(ranked, function(a, b)
    if a.rank ~= b.rank then
      return a.rank < b.rank
    end
    return a.index < b.index
  end)
  for index, entry in ipairs(ranked) do
    buttons[index] = entry.button
  end
end

local function sceneFor(name)
  if string.find(name, "^ZM") then
    return "zombies"
  elseif string.find(name, "^CP") then
    return "campaign"
  elseif string.find(name, "^MP") or string.find(name, "^FR") or string.find(name, "^Arena") then
    return "multiplayer"
  end
  return "main"
end

local function useTarget(id, rows)
  local target = LobbyData:UITargetFromId(id)
  local name = target and target.name or ""
  local scene = sceneFor(name)
  current.name = name
  current.scene = scene
  current.layout = LAYOUTS[scene]
  if string.find(name, "Game") or string.find(name, "Theater") or rows and rows > 11 then
    current.layout = LAYOUTS.lobby
  end
  current.rows = rows or current.rows
end

local refresh = nil

local addButtonsForTarget = CoD.LobbyMenus.AddButtonsForTarget
CoD.LobbyMenus.AddButtonsForTarget = function(controller, id)
  local buttons = addButtonsForTarget(controller, id)
  if buttons then
    for _, button in ipairs(buttons) do
      button.isLastButtonInGroup = false
    end
    local target = LobbyData:UITargetFromId(id)
    if target and target.name == "CPLobbyOnline" then
      local bonus = CoD.LobbyButtons.BONUSMODES_ONLINE
      table.insert(buttons, {
        optionDisplay = bonus.stringRef,
        action = bonus.action,
        param = bonus.param,
        customId = bonus.customId,
        isLargeButton = false,
        isLastButtonInGroup = false,
        disabled = false,
        selected = false,
      })
    end
    if id == LobbyData.UITargets.UI_MODESELECT.id then
      table.insert(buttons, optionsButton())
      orderMain(buttons)
    elseif target and not string.find(target.name, "Game") and not string.find(target.name, "Theater") then
      table.insert(buttons, optionsButton())
    end
    useTarget(id, #buttons)
    if refresh then
      refresh()
    end
  end
  return buttons
end

-- The lobby menu ----------------------------------------------------------------

local function childNamed(parent, id)
  local child = parent and parent:getFirstChild()
  while child do
    if child.id == id then
      return child
    end
    child = child:getNextSibling()
  end
  return nil
end

local function newBackground()
  local scene = LUI.UIImage.new()
  scene:setLeftRight(true, true, 0, 0)
  scene:setTopBottom(true, true, 0, 0)
  scene:setImage(RegisterImage("trapshack_scene"))
  scene.id = "TrapShackScene"
  return scene
end

local UNIT = 1280 / 1672 -- a pixel of the approved artwork

local HEADINGS = {
  zombies = { image = "heading_zombies", box = { 44, 200, 446, 300 } },
  campaign = { image = "heading_campaign", box = { 98, 384, 512, 484 } },
}
local TITLES = { zombies = "ZOMBIES", multiplayer = "MULTIPLAYER", campaign = "CAMPAIGN", main = "PRIVATE LOBBY" }

local function placePixels(element, box)
  element:setLeftRight(true, false, box[1] * UNIT, box[3] * UNIT)
  element:setTopBottom(true, false, box[2] * UNIT, box[4] * UNIT)
end

local function placeHeading(menu)
  local layout, parts = current.layout, menu.tsHeading
  local lobby = layout == LAYOUTS.lobby
  local drawn = not lobby and HEADINGS[current.scene] or nil
  parts:setAlpha(lobby and 1 or 0)
  menu.tsDrawn:setAlpha(drawn and 1 or 0)
  menu.tsLogo:setAlpha(layout.logo and 1 or 0)
  if drawn then
    menu.tsDrawn:setImage(picture(drawn.image))
    placePixels(menu.tsDrawn, drawn.box)
  end
  if layout.logo then
    placePixels(menu.tsLogo, layout.logo)
  end
  if lobby then
    local left, top = layout.left + 4, 84
    parts.title:setText(TITLES[current.scene])
    parts.icon:setLeftRight(true, false, left, left + 42)
    parts.icon:setTopBottom(true, false, top, top + 42)
    parts.title:setLeftRight(true, false, left + 58, left + 500)
    parts.title:setTopBottom(true, false, top - 6, top + 46)
    parts.line:setLeftRight(true, false, left - 6, left + 300)
    parts.line:setTopBottom(true, false, top + 48, top + 60)
  end
end

local function onlyMe()
  local ok, count = pcall(function()
    local lobby = Engine.IsLobbyActive(Enum.LobbyType.LOBBY_TYPE_GAME) and Enum.LobbyType.LOBBY_TYPE_GAME
      or Enum.LobbyType.LOBBY_TYPE_PRIVATE
    return Engine.GetLobbyClientCount(lobby)
  end)
  return ok and count ~= nil and count <= 1
end

local function hideForGood(element)
  if element then
    element:setAlpha(0)
    element.setAlpha = function() end
  end
end

-- The game tilts its lists. The artwork is flat.
local function flatten(element)
  if element then
    element:setYRot(0)
    element.setYRot = function() end
  end
end

local function hideImages(parent)
  local child = parent and parent:getFirstChild()
  while child do
    if child.id == "LUIImage" or child.id == "fe_BTNBG" then
      hideForGood(child)
    end
    child = child:getNextSibling()
  end
end

-- Hints sit on the picture without a bar, all of them on the left.
local function styleFooter(menu)
  local footer = childNamed(menu, "fe_FooterContainer")
  hideImages(footer)
  local right = childNamed(footer, "fe_RightContainer")
  hideImages(right)
  local prompt = right and right:getFirstChild()
  while prompt do
    if prompt.id == "fe_FooterButtonPromptWithContainer" then
      -- The first of its pictures after the backing is the controller button.
      local child = prompt:getFirstChild()
      local seen = 0
      while child do
        if child.id == "fe_BTNBG" then
          hideForGood(child)
        elseif child.id == "LUIImage" then
          seen = seen + 1
          if seen <= 6 then
            hideForGood(child)
          end
        end
        child = child:getNextSibling()
      end
    end
    prompt = prompt:getNextSibling()
  end
  if right then
    right:setLeftRight(true, false, -480, 402)
  end
  local left = childNamed(footer, "fe_LeftContainer")
  if left then
    left:setLeftRight(true, false, 30, 360)
  end
  menu.tsNat = childNamed(footer, "fe_NAT")
end

local lobbyMenu = nil

-- The player list, chat and network type matter once there is a party.
local function showPeople(menu)
  local alpha = current.layout ~= LAYOUTS.lobby and onlyMe() and 0 or 1
  for _, element in ipairs({ childNamed(menu, "ClientList"), childNamed(menu, "ChatClientContainer"), menu.tsNat }) do
    element:setAlpha(alpha)
  end
end

refresh = function()
  local menu = lobbyMenu
  if not menu or not menu.tsScene then
    return
  end
  game.showmenuscene(current.scene)
  local layout = current.layout
  local pitch = pitchFor(layout, current.rows)
  menu.tsList:setLeftRight(true, false, layout.left, layout.left + 610)
  menu.tsList:setTopBottom(true, false, layout.top - 4, layout.top + 460)
  local list = childNamed(menu.tsList, "selectionList")
  if list then
    list:setSpacing(4)
    for button in pairs(styled) do
      pcall(placeButton, button)
    end
    pcall(list.updateLayout, list)
  end
  menu.tsPitch = pitch
  placeHeading(menu)
  showPeople(menu)
end

local function styleLobby(menu)
  local left = childNamed(menu, "LeftContainer")
  menu.tsList = childNamed(left, "selectionList")
  if not left or not menu.tsList then
    return
  end
  -- The game's own decoration makes way for the picture.
  local child = menu:getFirstChild()
  while child do
    if child.id == "LUIImage" then
      hideForGood(child)
    end
    child = child:getNextSibling()
  end
  flatten(left)
  flatten(menu.tsList)
  flatten(childNamed(menu, "ClientList"))
  styleFooter(menu)
  child = left:getFirstChild()
  while child do
    if child.id == "LUIImage" or child.id == "FE_3dTitleContainer" or child.id == "FE_FeaturedCardsContainer" then
      hideForGood(child)
    end
    child = child:getNextSibling()
  end
  child = menu.tsList:getFirstChild()
  while child do
    if child.id == "LUIImage" then
      hideForGood(child)
    end
    child = child:getNextSibling()
  end

  menu.tsLogo = newImage(menu, "logo", 0)
  menu.tsDrawn = newImage(menu, "heading_zombies", 0)
  local heading = LUI.UIElement.new()
  heading:setLeftRight(true, true, 0, 0)
  heading:setTopBottom(true, true, 0, 0)
  menu:addElement(heading)
  heading.icon = newImage(heading, "icon_three")
  heading.icon:setRGB(RED[1], RED[2], RED[3])
  heading.title = newText(heading, FONT, WHITE)
  heading.line = newImage(heading, "line")
  menu.tsHeading = heading

  local scene = newBackground()
  scene:addElementBefore(menu:getFirstChild())
  menu.tsScene = scene
  lobbyMenu = menu

  local timer = LUI.UITimer.newElementTimer(250, false, function()
    local nav = LobbyData.GetLobbyNav()
    if nav ~= menu.tsNav then
      menu.tsNav = nav
      useTarget(nav)
      refresh()
    end
    showPeople(menu)
  end)
  menu:addElement(timer)
  LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
    if lobbyMenu == menu then
      lobbyMenu = nil
      game.showmenuscene("")
    end
  end)
  refresh()
end

-- The title screen ----------------------------------------------------------------

local function styleTitle(menu)
  local prompt = childNamed(menu, "StartLabel") or menu.StartLabel
  local child = menu:getFirstChild()
  while child do
    if child.id == "LUIImage" then
      hideForGood(child)
    end
    child = child:getNextSibling()
  end
  hideForGood(prompt)
  hideForGood(childNamed(menu, "fe_FooterContainerMain"))
  local scene = newBackground()
  scene:addElementBefore(menu:getFirstChild())

  local width, height = 414, 71
  local box = newImage(menu, "prompt")
  local glow = newImage(menu, "prompt_glow")
  for _, element in ipairs({ box, glow }) do
    element:setLeftRight(false, false, -width / 2, width / 2)
    element:setTopBottom(true, false, 626 - height / 2, 626 + height / 2)
  end
  local words = newImage(menu, "press_start")
  words:setLeftRight(true, false, 655 * UNIT, 1055 * UNIT)
  words:setTopBottom(true, false, 796 * UNIT, 842 * UNIT)

  -- Slow and gentle, never a blink.
  local bright = true
  local function breathe()
    bright = not bright
    glow:completeAnimation()
    glow:beginAnimation("keyframe", 1900, false, false, LINEAR)
    glow:setAlpha(bright and 1 or 0.55)
  end
  breathe()
  menu:addElement(LUI.UITimer.newElementTimer(1900, false, breathe))
  game.showmenuscene("press")
  LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
    if not lobbyMenu then
      game.showmenuscene("")
    end
  end)
end

local function wrapMenu(name, style)
  local create = LUI.createMenu[name]
  if not create then
    return
  end
  LUI.createMenu[name] = function(controller, ...)
    local menu = create(controller, ...)
    if menu then
      -- The plain menu still works if anything here does not.
      local ok, problem = pcall(style, menu)
      if not ok then
        print("TrapShack look: " .. tostring(problem))
      end
    end
    return menu
  end
end

wrapMenu("Main", styleTitle)
wrapMenu("Lobby", styleLobby)
