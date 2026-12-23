-- The TrapShack menus: moving backgrounds, buttons, headings and hints.
-- Loaded after the scripts that add buttons, so that it sees all of them.
if not CoD.isFrontend or not CoD.LobbyButtons or not game or not game.showmenuscene then
  if CoD.isFrontend then
    print("TrapShack menus not shown: lobby buttons " .. tostring(CoD.LobbyButtons) .. ", game " .. tostring(game))
  end
  return
end
if not Engine.DvarBool(nil, "trapshack_menuLook") then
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
  main = { left = 28, top = 252, width = 302, pitch = 48.6, text = 32, bottom = 640, taper = 7.5 },
  zombies = { left = 47, top = 246, width = 288, pitch = 44.2, text = 28, bottom = 640 },
  multiplayer = {
    left = 40,
    top = 311,
    width = 330,
    pitch = 45.6,
    text = 28,
    bottom = 640,
    logo = { 96, 78, 632, 362 },
  },
  campaign = {
    left = 73,
    top = 378,
    width = 314,
    pitch = 39.6,
    text = 26,
    bottom = 640,
    logo = { 92, 78, 628, 362 },
  },
  -- Private lobbies have more buttons and no big logo.
  lobby = { left = 40, top = 196, width = 300, pitch = 40, text = 26, bottom = 436 },
}

local ICONS = {
  { "start", "play" },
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
  { "public", "rifles" },
  { "resume", "play" },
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

local MAIN_ORDER = { "btnZM", "btnMP", "btnCP", "btnMods", "btnWorkshop", "btnOptions", "btnQuit" }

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
  -- On the main menu each button is a little shorter than the one above.
  if layout.taper and self.tsOrder then
    width = width - layout.taper * (self.tsOrder - 1)
  end
  local size = math.min(layout.text, height * 0.78)
  local icon = height * 0.7
  self:setLeftRight(true, false, 0, width)
  self:setTopBottom(true, false, 0, height)
  placePanel(self.tsPanel, width, height)
  placePanel(self.tsFocus, width, height)
  self.tsIcon:setLeftRight(true, false, 37 - icon / 2, 37 + icon / 2)
  self.tsIcon:setTopBottom(true, false, (height - icon) / 2, (height + icon) / 2)
  -- Drawn twice a hair apart: the game has no bold cut of this font.
  for index, label in ipairs(self.tsLabels) do
    label:setLeftRight(true, false, 80 + index * 0.6, width - 10)
    label:setTopBottom(true, false, (height - size) / 2, (height + size) / 2)
  end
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
  for _, label in ipairs(self.tsLabels) do
    label:setAlpha(alpha)
  end
  self.tsIcon:setAlpha(alpha)
  local color = self.tsRed and not focused and RED or WHITE
  self.tsIcon:setRGB(color[1], color[2], color[3])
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
  self.tsLabels = { newText(self, FONT, WHITE), newText(self, FONT, WHITE) }
  self.clipsPerState = clipsFor(self)
  placeButton(self)

  self:linkToElementModel(self, "displayText", true, function(model)
    local value = Engine.GetModelValue(model)
    if value then
      for _, label in ipairs(self.tsLabels) do
        label:setText(Engine.Localize(value))
      end
    end
  end)
  self:linkToElementModel(self, "customId", true, function(model)
    local id = Engine.GetModelValue(model)
    self.tsOrder = nil
    for index, name in ipairs(MAIN_ORDER) do
      if string.find(tostring(id), name, 1, true) == 1 then
        self.tsOrder = index
      end
    end
    placeButton(self)
    local icon = iconFor(id)
    self.tsIcon:setImage(picture("icon_" .. icon))
    self.tsRed = icon == "three"
    showFocus(self, self:isInFocus(), 0)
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

-- Not part of this menu: the store is under Multiplayer, and playing offline needs no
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

local rowsOf = {}

-- Takes the screen the lobby is on: buttons are also made ahead for others.
local function readTarget()
  local id = LobbyData.GetLobbyNav()
  local target = LobbyData:UITargetFromId(id)
  local name = target and target.name or ""
  local scene = sceneFor(name)
  current.name = name
  current.scene = scene
  current.rows = rowsOf[id] or 7
  if string.find(name, "Game") or string.find(name, "Theater") or current.rows > 11 then
    current.layout = LAYOUTS.lobby
  else
    current.layout = LAYOUTS[scene]
  end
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
    rowsOf[id] = #buttons
    readTarget()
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
    local left, top = layout.left + 4, 136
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

-- The game tilts its lists and moves them away. The artwork is flat.
local function flatten(element)
  if element then
    element:setYRot(0)
    element:setZoom(0)
    element.setYRot = function() end
    element.setZoom = element.setYRot
  end
end

local function isBacking(id)
  id = tostring(id)
  return id == "fe_BTNBG"
    or id == "FE_ButtonPanelShaderContainer"
    or id == "LobbyStreamerBlackFade"
    or string.find(id, "Background") ~= nil
    or string.find(id, "BG$") ~= nil
end

local function hideImages(parent)
  local child = parent and parent:getFirstChild()
  while child do
    if child.id == "LUIImage" or isBacking(child.id) then
      hideForGood(child)
    end
    child = child:getNextSibling()
  end
end

-- The pale bar above the player list becomes a dark one with a red line.
local function styleListHeader(header)
  if not header or header.tsStyled then
    return
  end
  header.tsStyled = true
  local child = header:getFirstChild()
  local text = nil
  while child do
    if child.id == "LUIText" then
      text = child
    else
      hideForGood(child)
    end
    child = child:getNextSibling()
  end
  local bar = newImage(header, "button")
  bar:setLeftRight(true, false, 50, 420)
  bar:setTopBottom(true, false, -4, 30)
  if text then
    text:setRGB(WHITE[1], WHITE[2], WHITE[3])
    text.setRGB = function() end
    text:setPriority(10)
  end
end

-- Above the border of the artwork instead of on it.
local function raise(element)
  if element then
    local fromTop, fromBottom, top, bottom = element:getLocalTopBottom()
    element:setTopBottom(fromTop, fromBottom, top - 26, bottom - 26)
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
  menu.tsHints = right
  local left = childNamed(footer, "fe_LeftContainer")
  if left then
    left:setLeftRight(true, false, 30, 360)
  end
  menu.tsNat = childNamed(footer, "fe_NAT")
  raise(menu.tsNat)
  if footer then
    menu.tsFooter = footer
    menu.tsFooterTop = select(3, footer:getLocalTopBottom())
  end
  raise(childNamed(menu, "ChatClientContainer"))
  hideForGood(childNamed(footer, "fe_InspectionViewButton"))
end

local lobbyMenu = nil

-- The player list, chat and network type matter once there is a party.
local function showPeople(menu)
  local clients = childNamed(menu, "ClientList")
  local child = clients and clients:getFirstChild()
  while child do
    if child.id == "FE_ListSubHeader" or child.id == "FE_ListHeaderFull" then
      pcall(styleListHeader, child)
    end
    child = child:getNextSibling()
  end
  local alpha = current.layout ~= LAYOUTS.lobby and onlyMe() and 0 or 1
  for _, element in ipairs({
    clients,
    childNamed(menu, "ChatClientContainer"),
    childNamed(menu.tsList, "FE_LobbyStatus"),
    menu.tsNat,
  }) do
    element:setAlpha(alpha)
  end
  -- When a match starts the footer slides out below the screen. The network
  -- type sits higher than the rest of it and would not quite get there.
  if menu.tsFooter and menu.tsNat and select(3, menu.tsFooter:getLocalTopBottom()) > menu.tsFooterTop + 4 then
    menu.tsNat:setAlpha(0)
  end
end

-- The menus on top of the lobby that show the plain dark background.
local covers = setmetatable({}, { __mode = "k" })

local function sceneNow()
  for menu in pairs(covers) do
    local ok, open = pcall(menu.getParent, menu)
    if ok and open then
      return "backdrop"
    end
    covers[menu] = nil
  end
  return current.scene
end

refresh = function()
  local menu = lobbyMenu
  if not menu or not menu.tsScene then
    return
  end
  menu.tsShown = sceneNow()
  game.showmenuscene(menu.tsShown)
  local layout = current.layout
  menu.tsList:tsLeftRight(true, false, layout.left, layout.left + 610)
  menu.tsList:tsTopBottom(true, false, layout.top - 4, layout.top + 460)
  if menu.tsHints then
    -- Private lobbies have one hint more.
    local right = layout == LAYOUTS.lobby and 592 or 402
    menu.tsHints:setLeftRight(true, false, right - 882, right)
  end
  local list = childNamed(menu.tsList, "selectionList")
  if list then
    list:setSpacing(4)
    for button in pairs(styled) do
      pcall(placeButton, button)
    end
    pcall(list.updateLayout, list)
  end
  if menu.tsMap then
    menu.tsMap:setScale(0.8)
    menu.tsMap:setLeftRight(true, false, 8, 363)
    menu.tsMap:setTopBottom(true, false, 466, 646)
  end
  -- Keeps the line under the buttons clear of the countdown above the map.
  local help = childNamed(menu.tsList, "FE_ListHelp")
  if help then
    help:setTopBottom(true, false, 0, layout == LAYOUTS.lobby and 20 or 32)
  end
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
  -- Only this script places the buttons, not the game's own states.
  menu.tsList.tsLeftRight, menu.tsList.tsTopBottom = menu.tsList.setLeftRight, menu.tsList.setTopBottom
  menu.tsList.setLeftRight = function() end
  menu.tsList.setTopBottom = menu.tsList.setLeftRight
  flatten(childNamed(menu, "ClientList"))
  styleFooter(menu)
  menu.tsMap = childNamed(menu, "MapVote")
  flatten(menu.tsMap)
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

  local timer = LUI.UITimer.newElementTimer(50, false, function()
    local nav = LobbyData.GetLobbyNav()
    if nav ~= menu.tsNav then
      menu.tsNav = nav
      readTarget()
      refresh()
    end
    if sceneNow() ~= menu.tsShown then
      menu.tsShown = sceneNow()
      game.showmenuscene(menu.tsShown)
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

-- Other menus --------------------------------------------------------------------

-- Lists and settings. Menus that show a weapon or a character keep their own
-- background, which is where the game draws it.
local WITH_BACKDROP = {
  StartMenu_Main = true,
  Social_Main = true,
  ChangeMap = true,
  ChangeGameMode = true,
  EditCodCasterSettings = true,
  Leaderboard_GameMode = true,
  LeaderboardMain = true,
  Theater_SelectFilm = true,
  MenuModsLoad = true,
  WeaponBuildKitsCategorySelect = true,
  TrapShackQuickSettingsMenu = true,
  TrapShackWorkshopMenu = true,
}

-- Small lists that open beside a lobby button.
local function placeFlyout(menu)
  local options = childNamed(menu, "Options") or menu.Options
  if not options or not string.find(tostring(menu.menuName), "Flyout") then
    return
  end
  flatten(options)
  local layout = current.layout
  local left, top = layout.left + layout.width + 22, layout.top + pitchFor(layout, current.rows)
  local _, _, y1, y2 = options:getLocalTopBottom()
  options:setLeftRight(true, false, left, left + 280)
  options:setTopBottom(true, false, top, top + (y2 - y1))
end

local function styleOther(menu)
  placeFlyout(menu)
  if not WITH_BACKDROP[menu.menuName] or menu.tsScene then
    return
  end
  local child = menu:getFirstChild()
  while child do
    local id = tostring(child.id)
    if id == "GameSettings_Background" then
      -- This one holds the title and the hints as well.
      hideImages(child)
    elseif isBacking(id) then
      hideForGood(child)
    elseif id == "LUIImage" then
      local across, _, x1, x2 = child:getLocalLeftRight()
      local down, _, y1, y2 = child:getLocalTopBottom()
      if across ~= nil and (x2 - x1 >= 1270 or x1 <= 0 and x2 == 0) and (y2 - y1 >= 710 or y1 <= 0 and y2 == 0) then
        hideForGood(child)
      end
    end
    child = child:getNextSibling()
  end
  menu.tsScene = newBackground()
  menu.tsScene:addElementBefore(menu:getFirstChild())
  covers[menu] = true
  -- The lobby below stands still meanwhile, so this one changes the picture.
  game.showmenuscene("backdrop")
  LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
    covers[menu] = nil
    game.showmenuscene(sceneNow())
  end)
end

local root = LUI.roots.UIRootFull
local addElement = root.addElement
root.addElement = function(self, element, ...)
  if element and element.menuName then
    local ok, problem = pcall(styleOther, element)
    if not ok then
      print("TrapShack look: " .. tostring(problem))
    end
  end
  return addElement(self, element, ...)
end

wrapMenu("Main", styleTitle)
wrapMenu("Lobby", styleLobby)
