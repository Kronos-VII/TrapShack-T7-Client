-- The TrapShack menus: moving backgrounds, buttons, headings and hints.
-- Loaded after the scripts that add buttons, so that it sees all of them.
if not CoD.isFrontend then
  require("match_pages")
  return
end
if not CoD.isFrontend or not CoD.LobbyButtons or not game or not game.showmenuscene then
  if CoD.isFrontend then
    print("TrapShack menus not shown: lobby buttons " .. tostring(CoD.LobbyButtons) .. ", game " .. tostring(game))
  end
  return
end
if not Engine.DvarBool(nil, "trapshack_menuLook") then
  return
end

local titles = require("page_titles")
local BOLD, REGULAR = titles.bold, titles.regular
local hideForGood, flatten = titles.hideForGood, titles.flatten

local WHITE = { 0.953, 0.953, 0.957 }
local GREY = { 0.702, 0.702, 0.729 }
local DIM = { 0.773, 0.749, 0.769 }
local LINE = { 0.275, 0.125, 0.153 }
local FOCUS_TIME = 150
local ENTER_TIME = 220
local LINEAR = CoD.TweenType.Linear
local LEFT_ALIGN = Enum.LUIAlignment.LUI_ALIGNMENT_LEFT
local CENTER_ALIGN = Enum.LUIAlignment.LUI_ALIGNMENT_CENTER
local RIGHT_ALIGN = Enum.LUIAlignment.LUI_ALIGNMENT_RIGHT

-- The design is drawn for 1920 x 1080, the game counts in 1280 x 720.
local U = 1 / 1.5

local function picture(name)
  return RegisterImage("trapshack_ui_" .. name)
end

local GAP = 9
local RAIL = { left = 60 * U, top = 276 * U, width = 460 * U, height = 67 * U, pitch = 76 * U, bottom = 884 * U }

-- The three modes are cards, everything else on that page is a small button.
local CARDS = {
  btnMP = { x = 60, art = "multiplayer", caption = "Competitive matches" },
  btnZM = { x = 672, art = "zombies", caption = "Solo and co-op survival" },
  btnCP = { x = 1284, art = "campaign", caption = "Story missions" },
}
local CARD = { top = 218, width = 576, height = 600 }
local TAB = { top = 856, width = 288, height = 59, pitch = 312 }

local ICONS = {
  { "btnzm", "zombies" },
  { "btnmp", "multiplayer" },
  { "btncp", "campaign" },
  { "mods", "mods" },
  { "workshop", "workshop" },
  { "quit", "quit" },
  { "option", "settings" },
  { "ranked", "leaderboard" },
  { "setting", "settings" },
  { "barracks", "leaderboard" },
  { "megachew", "flask" },
  { "factory", "flask" },
  { "cookbook", "book" },
  { "recipe", "book" },
  { "gobblegum", "gum" },
  { "bubblegum", "gum" },
  { "weaponbuild", "weapon-kits" },
  { "cac", "weapon-kits" },
  { "class", "weapon-kits" },
  { "loadout", "weapon-kits" },
  { "scorestreak", "leaderboard" },
  { "specialist", "multiplayer" },
  { "character", "multiplayer" },
  { "party", "lock" },
  { "start", "play" },
  { "solo", "play" },
  { "ready", "play" },
  { "resume", "play" },
  { "publicmatch", "play" },
  { "findmatch", "play" },
  { "training", "play" },
  { "private", "lock" },
  { "custom", "multiplayer" },
  { "play", "play" },
  { "map", "map" },
  { "mission", "map" },
  { "difficulty", "difficulty" },
  { "intel", "book" },
  { "store", "store" },
  { "blackmarket", "store" },
  { "bonus", "book" },
  { "bot", "multiplayer" },
  { "setup", "settings" },
}

local function iconFor(id)
  local name = string.lower(tostring(id or ""))
  for _, entry in ipairs(ICONS) do
    if string.find(name, entry[1], 1, true) then
      return entry[2]
    end
  end
  return "settings"
end

-- These do something at once, all others open a page.
local function opensPage(id)
  local name = string.lower(tostring(id or ""))
  return not (string.find(name, "start", 1, true) or string.find(name, "party", 1, true) or string.find(name, "ready", 1, true) or string.find(name, "quit", 1, true))
end

local current

local MAIN_ORDER = { "btnZM", "btnMP", "btnCP", "btnMods", "btnWorkshop", "btnOptions", "btnQuit" }

current = { scene = "main", page = "main", rows = 7, name = "" }
local styled = setmetatable({}, { __mode = "k" })

-- Building blocks -------------------------------------------------------------

local function newImage(parent, name, alpha)
  local element = LUI.UIImage.new()
  if name then
    element:setImage(picture(name))
  end
  element:setMaterial(LUI.UIImage.GetCachedMaterial("ui_normal"))
  element:setAlpha(alpha or 1)
  parent:addElement(element)
  return element
end

local function newText(parent, font, color)
  local element = LUI.UIText.new()
  element:setTTF(font)
  element:setRGB(color[1], color[2], color[3])
  element:setAlignment(LEFT_ALIGN)
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_TOP)
  parent:addElement(element)
  return element
end

-- Everything below is in the units of the design.
local function place(element, x, y, width, height)
  element:setLeftRight(true, false, x * U, (x + width) * U)
  element:setTopBottom(true, false, y * U, (y + height) * U)
end

local function placeText(element, x, baseline, size, width, align)
  if align == RIGHT_ALIGN then
    x = x - width
  elseif align == CENTER_ALIGN then
    x = x - width / 2
  end
  element:setAlignment(align or LEFT_ALIGN)
  -- The game's idea of a font size is a little smaller than the design's.
  local height = size * 1.087
  place(element, x, baseline - height * 0.862, width, height)
end

local function glide(element, alpha, time)
  element:completeAnimation()
  if time > 0 then
    element:beginAnimation("keyframe", time, false, false, LINEAR)
  end
  element:setAlpha(alpha)
end

-- Only this script says how visible the element is, and changes are never sudden.
local function takeAlpha(element)
  if element and not element.tsAlpha then
    local set = element.setAlpha
    element.tsAlpha = -1
    element.tsSetAlpha = function(self, alpha, time)
      if self.tsHeld then
        self.tsHeld = alpha
        return
      end
      if self.tsAlpha == alpha then
        return
      end
      self.tsAlpha = alpha
      self:completeAnimation()
      if time and time > 0 then
        self:beginAnimation("keyframe", time, false, false, LINEAR)
      end
      set(self, alpha)
    end
    element.setAlpha = function() end
  end
  return element
end

-- Hidden now, and fading in once the game draws again: it often stands still
-- for a moment at a change of page, which would swallow the fade.
local function appear(element)
  if element.tsSetAlpha and not element.tsHeld and element.tsAlpha > 0 then
    local alpha = element.tsAlpha
    element:tsSetAlpha(0, 0)
    element.tsHeld = alpha
  end
end

local function release(element)
  local alpha = element.tsHeld
  if alpha then
    element.tsHeld = nil
    element:tsSetAlpha(alpha, ENTER_TIME)
  end
end

-- Buttons ---------------------------------------------------------------------

local function railPitch()
  return math.min(RAIL.pitch, (RAIL.bottom - RAIL.top) / math.max(current.rows, 1))
end

-- The pictures have 16 units of room around them for the glow.
local function placeFrame(element, width, height)
  place(element, -16, -16, width + 32, height + 32)
end

local function setShape(self, shape)
  if self.tsShape == shape then
    return
  end
  self.tsShape = shape
  local names = { row = { "row", "row_focus" }, tab = { "tab", "tab_focus" }, card = { "card_edge", "card_focus" } }
  self.tsPanel:setImage(picture(names[shape][1]))
  self.tsFocus:setImage(picture(names[shape][2]))
end

-- Where the button is on the page of modes, or nothing.
local function spotOf(self)
  if current.page ~= "main" or not self.tsId then
    return nil
  end
  for id, card in pairs(CARDS) do
    if string.find(self.tsId, id, 1, true) == 1 then
      return card
    end
  end
  return nil
end

local function placeButton(self)
  local card = spotOf(self)
  self.tsArt:setAlpha(card and 1 or 0)
  self.tsCaption:setAlpha(card and 1 or 0)
  if card then
    setShape(self, "card")
    self:tsPlace(card.x, CARD.top, CARD.width, CARD.height)
    place(self.tsArt, 0, 0, CARD.width, CARD.height)
    self.tsArt:setImage(picture("card_" .. card.art))
    placeFrame(self.tsPanel, CARD.width, CARD.height)
    placeFrame(self.tsFocus, CARD.width, CARD.height)
    place(self.tsIcon, 28, 476, 39, 39)
    placeText(self.tsLabel, 81, 520, 51, 440)
    placeText(self.tsCaption, 81, 558, 21, 440)
    self.tsCaption:setText(card.caption)
    place(self.tsArrow, 505, 505, 32, 32)
  elseif current.page == "main" then
    setShape(self, "tab")
    self:tsPlace(960 + ((self.tsColumn or 1) - ((current.tabs or 4) + 1) / 2) * TAB.pitch - TAB.width / 2, TAB.top, TAB.width, TAB.height)
    placeFrame(self.tsPanel, TAB.width, TAB.height)
    placeFrame(self.tsFocus, TAB.width, TAB.height)
    place(self.tsIcon, 31, 16, 27, 27)
    placeText(self.tsLabel, 77, 38, 27, TAB.width - 90)
  else
    setShape(self, "row")
    local width, height = 460, math.min(67, railPitch() / U - GAP)
    self:tsPlace(0, 0, width, height)
    placeFrame(self.tsPanel, width, height)
    placeFrame(self.tsFocus, width, height)
    local size = math.min(28, height * 0.44)
    place(self.tsIcon, 22, height / 2 - 15.5, 31, 31)
    placeText(self.tsLabel, 72, height / 2 + size * 0.34, size, 350)
    place(self.tsArrow, 402, height / 2 - 12, 24, 24)
  end
  self.tsArrow:setAlpha((card or current.page ~= "main") and opensPage(self.tsId) and 0.65 or 0)
end

local function showFocus(self, focused, time)
  local alpha = self.tsDisabled and 0.4 or 1
  glide(self.tsFocus, focused and alpha or 0, time)
  glide(self.tsPanel, focused and 0 or 1, time)
  self.tsLabel:setAlpha(alpha)
  self.tsIcon:setAlpha(alpha)
  -- The other two cards step back a little.
  local shade = (focused and 1 or 0.80) * alpha
  self.tsArt:completeAnimation()
  if time > 0 then
    self.tsArt:beginAnimation("keyframe", time, false, false, LINEAR)
  end
  self.tsArt:setRGB(shade, shade, shade)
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
  -- The game puts its buttons below each other. On the page of modes each has a
  -- place of its own.
  local across, down = self.setLeftRight, self.setTopBottom
  self.tsPlace = function(element, x, y, width, height)
    across(element, true, false, x * U, (x + width) * U)
    down(element, true, false, y * U, (y + height) * U)
  end
  self.setLeftRight = function(element, ...)
    if current.page ~= "main" then
      across(element, ...)
    end
  end
  self.setTopBottom = function(element, ...)
    if current.page ~= "main" then
      down(element, ...)
    end
  end
  self.tsArt = newImage(self, "card_zombies", 0)
  self.tsPanel = newImage(self, "row")
  self.tsFocus = newImage(self, "row_focus", 0)
  self.tsShape = "row"
  self.tsIcon = newImage(self, "icon_play")
  self.tsArrow = newImage(self, "icon_arrow", 0)
  self.tsLabel = newText(self, BOLD, WHITE)
  self.tsCaption = newText(self, REGULAR, DIM)
  self.clipsPerState = clipsFor(self)
  placeButton(self)

  self:linkToElementModel(self, "displayText", true, function(model)
    local value = Engine.GetModelValue(model)
    if value then
      self.tsLabel:setText(Engine.Localize(value))
    end
  end)
  self:linkToElementModel(self, "customId", true, function(model)
    local id = tostring(Engine.GetModelValue(model))
    self.tsId = id
    self.tsColumn = current.columns and current.columns[id] or 1
    self.tsIcon:setImage(picture("icon_" .. iconFor(id)))
    placeButton(self)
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

-- The menu opens on its first tab, Identity.
local function showOptionsTab(page)
  local tabs = page.FETabBar.Tabs.grid
  local tab = tabs:findItem(nil, { tabId = "options" }, false, nil)
  if tab then
    tabs:setActiveItem(tab)
  end
end

CoD.LobbyButtons.TRAPSHACK_OPTIONS = {
  stringRef = "MENU_OPTIONS_CAPS",
  action = function(self, element, controller, param, menu)
    pcall(showOptionsTab, OpenPopup(menu, "StartMenu_Main", controller))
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
  -- The small buttons stand side by side, in this order.
  current.columns, current.tabs = {}, 0
  for index, entry in ipairs(ranked) do
    local button = entry.button
    buttons[index] = button
    -- The first three are the modes.
    if entry.rank > 3 then
      current.tabs = current.tabs + 1
      current.columns[tostring(button.customId)] = current.tabs
    end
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
  current.rows = rowsOf[id] or 7
  if string.find(name, "Game") or string.find(name, "Theater") then
    current.page = "lobby"
    current.label = scene == "multiplayer" and "MATCH MENU" or "PRIVATE LOBBY"
  elseif scene == "main" then
    current.page = "main"
  else
    current.page = "entry"
    current.label = scene == "campaign" and "GAME LOBBY" or "MODE MENU"
  end
  current.mode = scene
  current.scene = current.page == "lobby" and scene == "zombies" and "zombies_lobby" or scene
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

local TITLES = {
  main = { "SELECT GAME MODE", 52 },
  zombies = { "ZOMBIES", 86 },
  multiplayer = { "MULTIPLAYER", 76 },
  campaign = { "CAMPAIGN", 83 },
}

-- The logo, the name of the page and the lines around it.
local function newHeading(menu)
  local heading = LUI.UIElement.new()
  heading:setLeftRight(true, true, 0, 0)
  heading:setTopBottom(true, true, 0, 0)
  menu:addElement(heading)
  place(newImage(heading, "brand"), 60, 33, 231, 91)

  local function bar(x, y, width, height, color)
    local element = newImage(heading)
    element:setRGB(color[1], color[2], color[3])
    place(element, x, y, width, height)
    return element
  end
  heading.divider = bar(315, 57, 1.5, 44, { 0.34, 0.2, 0.22 })
  heading.label = newText(heading, BOLD, GREY)
  heading.label:setLetterSpacing(2)
  placeText(heading.label, 339, 87, 21, 500)
  heading.sides = { bar(60, 176, 422, 1.5, LINE), bar(1438, 176, 422, 1.5, LINE) }
  heading.title = newText(heading, BOLD, WHITE)
  heading.title:setLetterSpacing(0.7)
  heading.rule = newImage(heading, "rule")
  place(heading.rule, 61, 252, 460, 2)
  menu.tsHeading = takeAlpha(heading)
  heading:tsSetAlpha(1)
end

local function placeHeading(menu)
  local heading, main = menu.tsHeading, current.page == "main"
  local title = TITLES[current.mode]
  heading.title:setText(title[1])
  if main then
    placeText(heading.title, 960, 191, title[2], 900, CENTER_ALIGN)
  else
    placeText(heading.title, 60, 223, title[2], 900)
    heading.label:setText(current.label)
  end
  for _, side in ipairs(heading.sides) do
    side:setAlpha(main and 1 or 0)
  end
  for _, element in ipairs({ heading.divider, heading.label, heading.rule }) do
    element:setAlpha(main and 0 or 1)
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

-- The game slides its parts out of the picture when a match starts. Ours fade.
local function holdStill(element)
  element.tsLeftRight, element.tsTopBottom = element.setLeftRight, element.setTopBottom
  element.setLeftRight = function() end
  element.setTopBottom = element.setLeftRight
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

-- Moves something the game has already placed.
local function shift(element, right, down)
  if element then
    local fromLeft, fromRight, x1, x2 = element:getLocalLeftRight()
    local fromTop, fromBottom, y1, y2 = element:getLocalTopBottom()
    element:setLeftRight(fromLeft, fromRight, x1 + right, x2 + right)
    element:setTopBottom(fromTop, fromBottom, y1 + down, y2 + down)
  end
end

-- The panels behind the players and the map ------------------------------------

local PANEL = { left = 1404, width = 456, top = 154, inner = 15 }
local ROWS = { left = 60, width = 348 } -- of the game's own player list

local function newPanel(menu, title, before)
  local panel = LUI.UIElement.new()
  panel:setLeftRight(true, true, 0, 0)
  panel:setTopBottom(true, true, 0, 0)
  panel.back = newImage(panel, "panel")
  -- Lines of their own, so that they stay thin at any height.
  local function line(color)
    local element = newImage(panel)
    element:setRGB(color[1], color[2], color[3])
    return element
  end
  local edge = { 0.259, 0.153, 0.173 }
  panel.edges = { line(edge), line(edge), line(edge), line(edge), line({ 0.224, 0.149, 0.169 }) }
  panel.mark = line({ 0.898, 0.035, 0.078 })
  panel.title = newText(panel, BOLD, WHITE)
  panel.title:setLetterSpacing(0.7)
  panel.title:setText(title)
  panel.info = newText(panel, BOLD, GREY)
  panel.info:setLetterSpacing(0.6)
  panel:addElementBefore(before)
  takeAlpha(panel)
  panel:tsSetAlpha(0)
  return panel
end

local function placePanel(panel, top, height, header, size)
  local x, width, thin = PANEL.left, PANEL.width, 1.5
  place(panel.back, x, top, width, height)
  place(panel.edges[1], x, top, width, thin)
  place(panel.edges[2], x, top + height - thin, width, thin)
  place(panel.edges[3], x, top, thin, height)
  place(panel.edges[4], x + width - thin, top, thin, height)
  place(panel.edges[5], x, top + header, width, thin)
  place(panel.mark, x, top, 82, 2.2)
  placeText(panel.title, x + 17, top + header - 17 + size * 0.04, size, 300)
end

local function lobbyValue(name)
  local ok, value = pcall(function()
    return Engine.GetModelValue(Engine.GetModel(Engine.GetGlobalModel(), "lobbyRoot.lobbyList." .. name))
  end)
  return ok and tonumber(value) or nil
end

local function countPlayers()
  local now, most = lobbyValue("playerCount"), lobbyValue("maxPlayers")
  if not now or not most then
    return ""
  end
  return string.format("%d / %d PLAYERS", now, most)
end

local function bottomOf(element)
  return select(4, element:getLocalTopBottom())
end

-- The list grows with every player. The panel grows with it, and once there is
-- no more room the list becomes smaller instead.
local function placePanels(menu)
  local clients, party, map = menu.tsClients, menu.tsParty, menu.tsMapPanel
  if not clients then
    return
  end
  local header, bottom = nil, 0
  local child = clients:getFirstChild()
  while child do
    if child.id == "FE_ListSubHeader" and not header then
      header = child
    elseif child.id == "lobbyList" or child.id == "FE_ListAdditonal" then
      bottom = math.max(bottom, bottomOf(child))
    end
    child = child:getNextSibling()
  end
  if not header or bottom <= 0 then
    return
  end
  hideForGood(header)
  local count = countPlayers()
  if menu.tsCounted == count and menu.tsBottom == bottom and menu.tsPanelPage == current.name then
    return
  end
  menu.tsCounted, menu.tsBottom, menu.tsPanelPage = count, bottom, current.name

  local lobby = current.page == "lobby"
  local first = 27 -- the header above the first player
  local room = (lobby and 924 - 26 - 262 - 18 or 880) - (PANEL.top + 64)
  local scale = math.min((PANEL.width - 2 * PANEL.inner) * U / ROWS.width, room * U / (bottom - first))
  local width, height = 479, 648
  local x = (PANEL.left + PANEL.width - PANEL.inner) * U - (ROWS.left + ROWS.width - width / 2) * scale
  local y = (PANEL.top + 64) * U - (first - height / 2) * scale
  clients:setScale(scale)
  clients:tsLeftRight(true, false, x - width / 2, x + width / 2)
  clients:tsTopBottom(true, false, y - height / 2, y + height / 2)

  local tall = 64 + (bottom - first) * scale / U + 12
  placePanel(party, PANEL.top, tall, 55, 29)
  placeText(menu.tsHint[1], PANEL.left + 18, PANEL.top + tall + 40, 21, PANEL.width - 36)
  placeText(menu.tsHint[2], PANEL.left + 18, PANEL.top + tall + 68, 18, PANEL.width - 36)
  placeText(menu.tsHint[3], PANEL.left + 18, PANEL.top + tall + 92, 18, PANEL.width - 36)
  placeText(party.info, PANEL.left + 438, PANEL.top + 36, 19, 300, RIGHT_ALIGN)
  party.info:setText(count)

  -- The picture of the map is 355 x 178 inside an element of its own size.
  local top = math.max(PANEL.top + tall + 18, 611)
  placePanel(map, top, 278, 46, 25)
  if menu.tsMap then
    local size = 0.944
    local cx, cy = (PANEL.left + 18 + 214) * U + 27 * size * 0.85, (top + 51 + 107) * U - 8 * size * 0.85
    menu.tsMap:setScale(size)
    menu.tsMap:tsLeftRight(true, false, cx - 177.5, cx + 177.5)
    menu.tsMap:tsTopBottom(true, false, cy - 90, cy + 90)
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
    elseif prompt.id == "FooterButtonDoublePrompts" or prompt.id == "FooterButtonPrompt" then
      shift(prompt, 0, -1.3)
    end
    prompt = prompt:getNextSibling()
  end
  menu.tsHints = right
  menu.tsBack = childNamed(footer, "fe_LeftContainer")
  if menu.tsBack then
    menu.tsBack:setLeftRight(true, false, 25, 355)
    shift(menu.tsBack, 0, -18)
  end
  shift(right, 0, -17)
  menu.tsNat = takeAlpha(childNamed(footer, "fe_NAT"))
  if menu.tsNat then
    menu.tsNat:setLeftRight(true, false, 764, 1112)
    menu.tsNat:setTopBottom(false, true, -51, -25)
  end
  if footer then
    menu.tsFooter = footer
    menu.tsFooterTop = select(3, footer:getLocalTopBottom())
  end
  menu.tsChat = takeAlpha(childNamed(menu, "ChatClientContainer"))
  shift(menu.tsChat, 0, -30)
  hideForGood(childNamed(footer, "fe_InspectionViewButton"))
end

local lobbyMenu = nil

-- The player list, chat and network type matter once there is a party.
-- For whoever is alone in a private lobby.
local HINTS = {
  closed = {
    "Playing with friends?",
    "Invite them from Social, or select Party Is Closed",
    "to let every friend in.",
  },
  open = {
    "Your friends can join now",
    "They press Join in TrapShack or in Steam.",
    "You can also invite them from Social.",
  },
}
local function showHint(menu, visible)
  local kind = Engine.DvarBool(nil, "friends_open") and "open" or "closed"
  for index, line in ipairs(menu.tsHint or {}) do
    if menu.tsHintKind ~= kind then
      line:setText(HINTS[kind][index])
    end
    line:tsSetAlpha(visible and 1 or 0, ENTER_TIME)
  end
  menu.tsHintKind = kind
end

local function showPeople(menu)
  pcall(placePanels, menu)
  local lobby = current.page == "lobby"
  -- The line of hints goes down when a match starts.
  local leaving = false
  if menu.tsFooter then
    leaving = math.abs(select(3, menu.tsFooter:getLocalTopBottom()) - menu.tsFooterTop) > 4
  end
  if leaving then
    lobby = false
  end
  local alpha = 0
  if lobby then
    alpha = 1
  elseif current.page ~= "main" and not leaving and not onlyMe() then
    alpha = 1
  end
  if menu.tsLeaving ~= leaving then
    menu.tsLeaving = leaving
    menu.tsList:tsSetAlpha(leaving and 0 or 1, ENTER_TIME)
  end
  for _, element in ipairs({ menu.tsClients or false, menu.tsParty or false, menu.tsChat or false, menu.tsStatus or false }) do
    if element then
      element:tsSetAlpha(alpha, ENTER_TIME)
    end
  end
  local choosing = false
  if alpha == 1 and menu.tsPlayer and menu.tsClients then
    choosing = menu.tsClients:doesElementOrChildHaveFocus()
  end
  showHint(menu, lobby and not choosing and onlyMe())
  -- The game takes the map away while a player is chosen.
  local map = lobby and not choosing
  for _, element in ipairs({ menu.tsMapPanel or false, menu.tsMap or false }) do
    if element then
      element:tsSetAlpha(map and 1 or 0, ENTER_TIME)
    end
  end
  if menu.tsPlayer then
    menu.tsPlayer:tsSetAlpha(choosing and 1 or 0, FOCUS_TIME)
  end
  if menu.tsNat then
    menu.tsNat:tsSetAlpha(alpha, ENTER_TIME)
  end
  -- The hints on the left are as wide as their words, the others follow.
  if menu.tsHints and menu.tsBack then
    local width = 0
    local child = menu.tsBack:getFirstChild()
    while child do
      width = math.max(width, select(4, child:getLocalLeftRight()))
      child = child:getNextSibling()
    end
    -- These grow to the left, some pages have more of them than others.
    local hints = 0
    child = menu.tsHints:getFirstChild()
    while child do
      if child.id ~= "LUIImage" then
        local _, _, x1, x2 = child:getLocalLeftRight()
        if x2 - x1 > 10 then
          hints = math.max(hints, -x1)
        end
      end
      child = child:getNextSibling()
    end
    if width + hints * 10000 ~= menu.tsFooterWidth then
      menu.tsFooterWidth = width + hints * 10000
      local right = 25 + width + hints + (width > 0 and 9 or -7)
      menu.tsHints:setLeftRight(true, false, right - 882, right)
    end
  end
end

-- The menus on top of the lobby that show the plain dark background.
local covers = setmetatable({}, { __mode = "k" })

-- All pages of the game with a title and hints of their own.
local pages = setmetatable({}, { __mode = "k" })

local function pageOpen()
  for menu in next, pages do
    local ok, parent = pcall(menu.getParent, menu)
    if ok and parent then
      return true
    end
  end
  return false
end

local function showScene(name, onPage)
  game.showmenuscene(name, onPage or pageOpen())
end

local function sceneNow()
  for menu in next, covers do
    local ok, open = pcall(menu.getParent, menu)
    if ok and open then
      return "backdrop"
    end
    covers[menu] = nil
  end
  return current.scene
end

-- What belongs to the page and fades in with it. The buttons work meanwhile.
local function appearAll(menu)
  local parts = {}
  for _, name in ipairs({ "tsList", "tsHeading", "tsClients", "tsParty", "tsMapPanel", "tsMap" }) do
    if menu[name] then
      parts[#parts + 1] = menu[name]
    end
  end
  for _, element in ipairs(parts) do
    appear(element)
  end
  menu:addElement(LUI.UITimer.newElementTimer(20, true, function()
    for _, element in ipairs(parts) do
      release(element)
    end
  end))
end

refresh = function()
  local menu = lobbyMenu
  if not menu or not menu.tsScene then
    return
  end
  menu.tsShown = sceneNow()
  showScene(menu.tsShown)
  local main = current.page == "main"
  -- The mouse only reaches what is inside this, and the cards fill the screen.
  menu.tsLeft:tsLeftRight(true, false, 0, main and 1280 or menu.tsLeftWidth)
  if main then
    menu.tsList:tsLeftRight(true, false, 0, 1280)
    -- With less room than its buttons would need below each other it moves up.
    menu.tsList:tsTopBottom(true, false, -4, 4000)
  else
    menu.tsList:tsLeftRight(true, false, RAIL.left, RAIL.left + 610)
    menu.tsList:tsTopBottom(true, false, RAIL.top - 4, RAIL.top + 460)
  end
  local list = menu.tsButtons
  if list then
    for button in next, styled do
      pcall(placeButton, button)
    end
    pcall(list.updateLayout, list)
  end
  local help = childNamed(menu.tsList, "FE_ListHelp")
  if help then
    help:setTopBottom(true, false, 0, current.page == "lobby" and 20 or 32)
    help:setAlpha(main and 0 or 1)
  end
  placeHeading(menu)
  showPeople(menu)
  if menu.tsPage ~= current.name then
    menu.tsPage = current.name
    appearAll(menu)
  end
end

-- Left, right, up and down between the cards and the buttons below them.
local function steer(list)
  local function centerOf(button)
    local x1, x2 = select(3, button:getLocalLeftRight())
    return (x1 + x2) / 2
  end
  local function neighbour(way)
    local here, others = nil, {}
    for button in next, styled do
      local ok, parent = pcall(button.getParent, button)
      if ok and parent and button.tsId then
        if button:isInFocus() then
          here = button
        else
          others[#others + 1] = button
        end
      end
    end
    if not here then
      -- Nothing is lit after some popups. Any direction lights the last one again.
      list:processEvent({ name = "gain_focus", controller = Engine.GetPrimaryController() })
      return nil
    end
    local x, card = centerOf(here), spotOf(here)
    local best, nearest = nil, 1e9
    for _, button in ipairs(others) do
      local away, otherCard = centerOf(button) - x, spotOf(button)
      local fits = false
      if way == "Left" or way == "Right" then
        if card and otherCard then
          fits = true
        elseif not card and not otherCard then
          fits = true
        end
        if way == "Left" and away >= 0 then
          fits = false
        elseif way == "Right" and away <= 0 then
          fits = false
        end
      elseif way == "Down" then
        if card and not otherCard then
          fits = true
        end
      elseif otherCard and not card then
        fits = true
      end
      if fits and math.abs(away) < nearest then
        best, nearest = button, math.abs(away)
      end
    end
    return best
  end
  for _, way in ipairs({ "Left", "Right", "Up", "Down" }) do
    local name = "navigateItem" .. way
    local original = list[name]
    list[name] = function(self, ...)
      if current.page ~= "main" then
        -- To the right are the players, when they are there to be seen.
        if way == "Right" and lobbyMenu and lobbyMenu.tsParty and lobbyMenu.tsParty.tsAlpha == 0 then
          return true
        end
        return original(self, ...)
      end
      local ok, there = pcall(neighbour, way)
      if ok and there then
        self:setActiveItem(there)
      end
      return true
    end
  end
end

local function styleLobby(menu)
  local left = childNamed(menu, "LeftContainer")
  menu.tsList = childNamed(left, "selectionList")
  if not left or not menu.tsList then
    return
  end
  -- The game's own decoration makes way for the picture, and so does the black
  -- it shows at each change of page until its 3D scene is there.
  local child = menu:getFirstChild()
  while child do
    if child.id == "LUIImage" or child.id == "LobbyStreamerBlackFade" then
      hideForGood(child)
    end
    child = child:getNextSibling()
  end
  flatten(left)
  flatten(menu.tsList)
  -- Only this script places the buttons, not the game's own states.
  local _, _, x1, x2 = left:getLocalLeftRight()
  menu.tsLeft, menu.tsLeftWidth = left, x2 - x1
  holdStill(left)
  holdStill(menu.tsList)
  takeAlpha(menu.tsList)
  menu.tsList:tsSetAlpha(1)
  menu.tsButtons = childNamed(menu.tsList, "selectionList")
  if menu.tsButtons then
    -- Only once: later the game may be in the middle of filling the list.
    menu.tsButtons:setSpacing(GAP * U)
    steer(menu.tsButtons)
  end
  menu.tsStatus = takeAlpha(childNamed(menu.tsList, "FE_LobbyStatus"))
  styleFooter(menu)
  menu.tsMap = childNamed(menu, "MapVote")
  flatten(menu.tsMap)
  takeAlpha(menu.tsMap)
  child = menu.tsMap and menu.tsMap:getFirstChild()
  while child do
    if child.id == "FE_TitleLine" or child.id == "MapVoteHeader" then
      hideForGood(child)
    elseif child.id == "LUIText" then
      local fromRight = child:getLocalLeftRight()
      local _, _, y1 = child:getLocalTopBottom()
      if y1 < 0 then
        if fromRight then
          -- "Game starting in 5", on the line of our title.
          child:setTTF(BOLD)
          child:setRGB(WHITE[1], WHITE[2], WHITE[3])
          child:setTopBottom(true, false, -9, 9)
          child.setRGB = function() end
          child.setTopBottom = child.setRGB
        else
          hideForGood(child)
        end
      end
    end
    child = child:getNextSibling()
  end
  if menu.tsMap then
    holdStill(menu.tsMap)
  end
  -- The emblem and card of a player open where the buttons were, which make room
  -- for them, and not on top of the list the player is chosen from.
  local player = childNamed(menu, "SelectedPlayerInfo")
  if player then
    flatten(player)
    player:completeAnimation()
    player:setLeftRight(true, false, RAIL.left, RAIL.left + 320)
    player:setTopBottom(true, false, RAIL.top - 14, RAIL.top + 634)
    player.setLeftRight = function() end
    player.setTopBottom = player.setLeftRight
    menu.tsPlayer = takeAlpha(player)
    player:tsSetAlpha(0)
  end
  local clients = childNamed(menu, "ClientList")
  if clients then
    flatten(clients)
    holdStill(clients)
    menu.tsClients = takeAlpha(clients)
    menu.tsParty = newPanel(menu, "PARTY", clients)
    menu.tsMapPanel = newPanel(menu, "SELECTED MAP", clients)
    menu.tsHint = {}
    for index, font in ipairs({ BOLD, REGULAR, REGULAR }) do
      local line = newText(menu, font, index == 1 and WHITE or DIM)
      menu.tsHint[index] = takeAlpha(line)
      line:tsSetAlpha(0)
    end
  end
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

  newHeading(menu)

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
    if sceneNow() ~= menu.tsShown or pageOpen() ~= menu.tsPaged then
      menu.tsShown = sceneNow()
      menu.tsPaged = pageOpen()
      showScene(menu.tsShown)
    end
    showPeople(menu)
  end)
  menu:addElement(timer)
  LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
    if lobbyMenu == menu then
      lobbyMenu = nil
      showScene("")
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

  place(newImage(menu, "logo"), 465, 257, 990, 391)
  local line = newImage(menu)
  line:setRGB(LINE[1], LINE[2], LINE[3])
  place(line, 660, 699, 600, 1.5)
  local button = LUI.UIElement.new()
  place(button, 750, 735, 420, 78)
  menu:addElement(button)
  placeFrame(newImage(button, "start"), 420, 78)
  local light = newImage(button, "start", 0)
  placeFrame(light, 420, 78)
  place(newImage(button, "icon_play"), 34, 23, 32, 32)
  local words = newText(button, BOLD, WHITE)
  words:setLetterSpacing(1.3)
  placeText(words, 222, 50, 38, 360, CENTER_ALIGN)
  words:setText("PRESS START")

  -- Slow and gentle, never a blink.
  local bright = false
  local function breathe()
    bright = not bright
    glide(light, bright and 0.35 or 0, 1900)
  end
  breathe()
  menu:addElement(LUI.UITimer.newElementTimer(1900, false, breathe))
  showScene("press")
  LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
    if not lobbyMenu then
      showScene("")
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
  ZMMapSelection = true,
  ChangeGameMode = true,
  EditCodCasterSettings = true,
  Leaderboard_GameMode = true,
  LeaderboardMain = true,
  Theater_SelectFilm = true,
  MenuModsLoad = true,
  WeaponBuildKitsCategorySelect = true,
  TrapShackQuickSettingsMenu = true,
  TrapShackWorkshopMenu = true,
  BarracksMP = true,
  BarracksZM = true,
  Scorestreaks = true,
  ChooseCharacterLoadout = true,
  ChoosePersonalizationCharacter = true,
}
-- Families of pages. They have small popups of their own, only the pages count.
local PAGES_WITH_BACKDROP = { "^StartMenu_Options_", "^GameSettings_", "^Challenges", "^CallingCards", "^Store", "^Prestige", "^CombatRecord" }
-- These show a weapon.
local WITH_WEAPON = {
  CombatRecordWeapons = true,
  CombatRecordWeaponsZM = true,
  CombatRecordEquipment = true,
  CombatRecordCybercore = true,
}

local function hasBackdrop(menu)
  if pages[menu] and not WITH_WEAPON[menu.menuName] then
    for _, name in ipairs(PAGES_WITH_BACKDROP) do
      if string.find(menu.menuName, name) then
        return true
      end
    end
  end
  return WITH_BACKDROP[menu.menuName]
end

-- Some reach a little past the edges.
local function fills(from, to, size)
  return to - from >= size or from <= 0 and math.abs(to) <= 4
end

-- Small lists that open beside a lobby button.
local function placeFlyout(menu)
  local options = childNamed(menu, "Options") or menu.Options
  if not options or not string.find(tostring(menu.menuName), "Flyout") then
    return
  end
  flatten(options)
  local left, top = RAIL.left + RAIL.width + 22, RAIL.top + railPitch()
  local _, _, y1, y2 = options:getLocalTopBottom()
  options:setLeftRight(true, false, left, left + 280)
  options:setTopBottom(true, false, top, top + (y2 - y1))
end

-- Seven digits run into the picture next to them.
local function spaceWallet(menu)
  local wallet = childNamed(menu, "StartMenu_CurrencyCounts")
  local points = childNamed(wallet, "StartMenu_CODpoints")
  if points then
    wallet:setLeftRight(false, true, -676, -472)
    points:setLeftRight(true, false, -26, 50)
    holdStill(wallet)
    holdStill(points)
  end
end

local function styleOther(menu)
  placeFlyout(menu)
  spaceWallet(menu)
  if menu.menuName ~= "Main" and menu.menuName ~= "Lobby" then
    if titles.style(menu) then
      pages[menu] = true
      showScene(sceneNow(), true)
      LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
        pages[menu] = nil
        showScene(sceneNow())
      end)
    end
  end
  if not hasBackdrop(menu) or menu.tsScene then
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
      if across ~= nil and down ~= nil and fills(x1, x2, 1270) and fills(y1, y2, 710) then
        hideForGood(child)
      end
    end
    child = child:getNextSibling()
  end
  menu.tsScene = newBackground()
  menu.tsScene:addElementBefore(menu:getFirstChild())
  covers[menu] = true
  -- Both show the same moving picture, so only the words change over.
  menu:setAlpha(0)
  menu:beginAnimation("keyframe", ENTER_TIME, false, false, LINEAR)
  menu:setAlpha(1)
  -- The lobby below stands still meanwhile, so this one changes the picture.
  showScene("backdrop", true)
  LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
    covers[menu] = nil
    showScene(sceneNow())
    if lobbyMenu and sceneNow() ~= "backdrop" then
      pcall(appearAll, lobbyMenu)
    end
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
