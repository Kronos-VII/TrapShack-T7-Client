-- Shows in a private lobby who has the picked map and is ready to play it.
if not CoD.isFrontend or not CoD.LobbyButtons or not game or not game.getreadycheck then
  return
end

local FONT = "fonts/RefrigeratorDeluxe-Regular.ttf"
local WIDTH = 330
local ROW_HEIGHT = 24
local HEADER_HEIGHT = 30
local MAX_ROWS = 6
-- Grows upwards from here, away from the player list.
local BOTTOM = 80
local CONFIRM_TIME = 8000
local READY = "CANCEL READY"
local NOT_READY = "READY UP"

local WHITE = { 0.93, 0.93, 0.93 }
local GREY = { 0.62, 0.62, 0.64 }
local GREEN = { 0.35, 0.82, 0.42 }
local RED = { 0.96, 0.2, 0.2 }

local check = { active = false, rows = {} }

-- The first press on Start says who is not ready, a second one starts anyway.
local confirm = nil

local function endConfirm()
  if not confirm then
    return
  end
  local model, label = confirm.model, confirm.label
  confirm = nil
  if model then
    -- The list may have been built again since.
    pcall(Engine.SetModelValue, model, label)
  end
end

local function guardStart(button)
  if type(button) ~= "table" or type(button.action) ~= "function" or button.trapshackGuarded then
    return
  end
  button.trapshackGuarded = true
  local start = button.action
  button.action = function(self, element, controller, param, menu)
    check = game.getreadycheck()
    if check.active and check.hosting and check.waiting_for ~= "" and not confirm then
      local parent = element and element:getModel()
      local model = parent and Engine.GetModel(parent, "displayText")
      confirm = {
        model = model,
        label = model and Engine.GetModelValue(model),
        ends = Engine.milliseconds() + CONFIRM_TIME,
      }
      if model then
        Engine.SetModelValue(model, "START ANYWAY")
      end
      return
    end
    endConfirm()
    return start(self, element, controller, param, menu)
  end
end

for _, name in ipairs({
  "MP_START_GAME",
  "MP_CUSTOM_START_GAME",
  "ZM_START_CUSTOM_GAME",
  "CP_START_GAME",
  "CP_CUSTOM_START_GAME",
  "CPZM_START_GAME",
  "CP_DOA_START_GAME",
}) do
  guardStart(CoD.LobbyButtons[name])
end

-- The label of the Ready button once it was pressed.
local readyLabel = nil

local function showReady()
  if readyLabel then
    pcall(Engine.SetModelValue, readyLabel, check.ready and READY or NOT_READY)
  end
end

local function toggleReady(element)
  game.toggleready()
  check = game.getreadycheck()
  local model = element and element:getModel()
  readyLabel = model and Engine.GetModel(model, "displayText")
  showReady()
end

-- What a guest can do about it is the first button of their lobby.
local function guestButton()
  if not check.active or check.hosting then
    return nil
  end
  if check.can_stop then
    return "STOP DOWNLOAD", game.stopreadydownload
  elseif check.can_fix then
    return "GET MISSING FILES", game.fixready
  elseif check.can_ready then
    return check.ready and READY or NOT_READY, toggleReady
  end
  return nil
end

local addButtonsForTarget = CoD.LobbyMenus.AddButtonsForTarget
CoD.LobbyMenus.AddButtonsForTarget = function(controller, id)
  local buttons = addButtonsForTarget(controller, id)
  check = game.getreadycheck()
  -- These are new buttons, so the old label is gone.
  readyLabel = nil
  local label, action = guestButton()
  if buttons and label then
    table.insert(buttons, 1, {
      optionDisplay = label,
      action = function(self, element)
        action(element)
      end,
      customId = "btnReadyCheck",
      isLargeButton = true,
      isLastButtonInGroup = true,
      disabled = false,
      selected = false,
    })
  end
  return buttons
end

local function image(parent, left, right, top, bottom, color, alpha)
  local element = LUI.UIImage.new()
  element:setLeftRight(true, false, left, right)
  element:setTopBottom(true, false, top, bottom)
  element:setRGB(color[1], color[2], color[3])
  element:setAlpha(alpha)
  parent:addElement(element)
  return element
end

local function text(parent, left, right, top, size, alignment)
  local element = LUI.UIText.new()
  element:setLeftRight(true, false, left, right)
  element:setTopBottom(true, false, top, top + size)
  element:setTTF(FONT)
  element:setAlignment(alignment)
  parent:addElement(element)
  return element
end

local function paint(element, color)
  element:setRGB(color[1], color[2], color[3])
end

local function createPanel(menu)
  local panel = LUI.UIElement.new()
  panel.id = "TrapShackReadyCheck"
  panel:setLeftRight(false, true, -64 - WIDTH, -64)
  panel:setTopBottom(false, true, -BOTTOM, -BOTTOM)
  panel:setAlpha(0)

  panel.back = image(panel, 0, WIDTH, 0, HEADER_HEIGHT, { 0.03, 0.03, 0.035 }, 0.86)
  image(panel, 0, 3, 0, HEADER_HEIGHT, RED, 1)
  panel.title = text(panel, 14, 200, 5, 20, Enum.LUIAlignment.LUI_ALIGNMENT_LEFT)
  panel.title:setText("READY CHECK")
  paint(panel.title, WHITE)
  panel.count = text(panel, 150, WIDTH - 12, 5, 20, Enum.LUIAlignment.LUI_ALIGNMENT_RIGHT)
  panel.map = text(panel, 14, WIDTH - 12, HEADER_HEIGHT + 1, 18, Enum.LUIAlignment.LUI_ALIGNMENT_LEFT)
  paint(panel.map, GREY)

  panel.rows = {}
  for index = 1, MAX_ROWS + 1 do
    local top = HEADER_HEIGHT + 24 + (index - 1) * ROW_HEIGHT
    panel.rows[index] = {
      name = text(panel, 14, 160, top, 20, Enum.LUIAlignment.LUI_ALIGNMENT_LEFT),
      state = text(panel, 150, WIDTH - 12, top, 20, Enum.LUIAlignment.LUI_ALIGNMENT_RIGHT),
    }
  end
  panel.note = text(panel, 14, WIDTH - 12, 0, 18, Enum.LUIAlignment.LUI_ALIGNMENT_LEFT)
  paint(panel.note, WHITE)

  -- Below the layers that cover the lobby while a match loads.
  if menu.MapVote then
    panel:addElementBefore(menu.MapVote)
  else
    menu:addElement(panel)
  end
  menu.trapshackReadyCheck = panel
  return panel
end

-- Longer text would wrap into the next line.
local function shorten(value, length)
  if #value <= length then
    return value
  end
  -- Never cut a letter of several bytes in half.
  while length > 0 and (string.byte(value, length + 1) or 0) >= 128 and string.byte(value, length + 1) < 192 do
    length = length - 1
  end
  return string.sub(value, 1, length) .. "..."
end

local function mapLine()
  local name = check.map_title
  if name == "" then
    local map = (Engine.GetGDTMapsTable() or {})[check.map]
    name = map and Engine.Localize(map.mapName) or check.map
  end
  if check.mod_title ~= "" then
    name = name .. "  +  " .. check.mod_title
  end
  return shorten(name, 42)
end

-- Those who need attention first.
local function rank(row)
  return row.problem and 1 or not row.ready and 2 or 3
end

local function note(ready)
  if confirm then
    return "Press again to start without them."
  elseif check.hosting and ready == #check.rows then
    return "Everybody is ready."
  elseif check.can_fix then
    return "Choose Get Missing Files to download them."
  elseif check.can_stop then
    return "You can get ready once the download is done."
  elseif check.can_ready and not check.ready then
    return "Choose Ready Up when you want to play."
  end
  return ""
end

local function update(panel)
  if not check.active then
    panel:setAlpha(0)
    return
  end
  local sorted, ready = {}, 0
  for index, row in ipairs(check.rows) do
    sorted[index] = { row = row, index = index }
    ready = ready + (row.ready and 1 or 0)
  end
  table.sort(sorted, function(a, b)
    local first, second = rank(a.row), rank(b.row)
    if first ~= second then
      return first < second
    end
    return a.index < b.index
  end)

  panel.count:setText(ready .. " of " .. #check.rows .. " ready")
  paint(panel.count, ready == #check.rows and GREEN or WHITE)
  panel.map:setText(mapLine())

  local shown = math.min(#sorted, MAX_ROWS)
  local hidden = #sorted - shown
  for index, line in ipairs(panel.rows) do
    local row = index <= shown and sorted[index].row
    if row then
      line.name:setText(row.own and "You" or row.name ~= "" and shorten(row.name, 15) or "Friend")
      paint(line.name, WHITE)
      line.state:setText(row.text)
      paint(line.state, row.ready and GREEN or row.problem and RED or GREY)
    elseif index == shown + 1 and hidden > 0 then
      line.name:setText("and " .. hidden .. " more")
      paint(line.name, GREY)
      line.state:setText("")
    else
      line.name:setText("")
      line.state:setText("")
    end
  end

  local lines = shown + (hidden > 0 and 1 or 0)
  local bottom = HEADER_HEIGHT + 24 + lines * ROW_HEIGHT
  local message = note(ready)
  panel.note:setText(message)
  panel.note:setTopBottom(true, false, bottom + 2, bottom + 20)
  if message ~= "" then
    bottom = bottom + 24
  end
  panel.back:setTopBottom(true, false, 0, bottom + 6)
  panel:setTopBottom(false, true, -BOTTOM - bottom - 6, -BOTTOM)
  panel:setAlpha(1)
end

local function lobbyMenu()
  local menu = LUI.roots.UIRootFull:getFirstChild()
  while menu ~= nil and menu.menuName ~= "Lobby" do
    menu = menu:getNextSibling()
  end
  return menu
end

local function tick()
  local wasReady = check.ready
  check = game.getreadycheck()
  if check.ready ~= wasReady then
    showReady()
  end
  if confirm and (Engine.milliseconds() > confirm.ends or not check.active or check.waiting_for == "") then
    endConfirm()
  end
  local menu = lobbyMenu()
  if menu and (check.active or menu.trapshackReadyCheck) then
    update(menu.trapshackReadyCheck or createPanel(menu))
  end
end

LUI.roots.UIRootFull:addElement(LUI.UITimer.newElementTimer(250, false, tick))
-- The buttons may already be there after a match, still without the check.
Engine.ForceNotifyModelSubscriptions(Engine.CreateModel(Engine.GetGlobalModel(), "lobbyRoot.lobbyButtonUpdate"))
