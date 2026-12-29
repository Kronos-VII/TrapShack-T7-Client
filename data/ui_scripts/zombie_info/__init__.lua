if CoD.isFrontend or Engine.CurrentSessionMode() ~= Enum.eModes.MODE_ZOMBIES then
  return
end

local POLL_MS = 250
local FADE_MS = 150
local LEFT = 24
local TOP = 40
local WIDTH = 164
local ROW_HEIGHT = 20
local PADDING = 6
local TEXT_HEIGHT = 15

local HIDE_BITS = {
  Enum.UIVisibilityBit.BIT_SCOREBOARD_OPEN,
  Enum.UIVisibilityBit.BIT_UI_ACTIVE,
  Enum.UIVisibilityBit.BIT_HIDE_FOR_FULLSCREEN_MENU,
  Enum.UIVisibilityBit.BIT_CAMERA_ANIM_HIDING_HUD,
  Enum.UIVisibilityBit.BIT_GAME_ENDED,
  Enum.UIVisibilityBit.BIT_IS_DEMO_PLAYING,
}

local function hudHidden(controller)
  if not Engine.IsVisibilityBitSet(controller, Enum.UIVisibilityBit.BIT_HUD_VISIBLE) then
    return true
  end
  for _, bit in ipairs(HIDE_BITS) do
    if Engine.IsVisibilityBitSet(controller, bit) then
      return true
    end
  end
  return false
end

local function clock(ms)
  local seconds = math.max(0, math.floor(ms / 1000))
  local hours = math.floor(seconds / 3600)
  local minutes = math.floor(seconds / 60) % 60
  if hours > 0 then
    return string.format("%d:%02d:%02d", hours, minutes, seconds % 60)
  end
  return string.format("%d:%02d", minutes, seconds % 60)
end

-- The game's menus count one more than the round on the screen
local function currentRound(controller)
  local model = Engine.GetModel(Engine.GetModelForController(controller), "GameScore.roundsPlayed")
  return (model and Engine.GetModelValue(model) or 0) - 1
end

local function createRow(panel, name)
  local row = {}
  local function text(alignment, color)
    local element = LUI.UIText.new()
    element:setTTF("fonts/default.ttf")
    element:setLeftRight(true, true, 12, -10)
    element:setAlignment(alignment)
    element:setRGB(color, color, color)
    panel:addElement(element)
    return element
  end
  row.name = text(Enum.LUIAlignment.LUI_ALIGNMENT_LEFT, 0.72)
  row.name:setText(name)
  row.value = text(Enum.LUIAlignment.LUI_ALIGNMENT_RIGHT, 1)
  return row
end

local function placeRow(row, index)
  local top = PADDING + index * ROW_HEIGHT + (ROW_HEIGHT - TEXT_HEIGHT) / 2
  for _, element in ipairs({ row.name, row.value }) do
    element:setTopBottom(true, false, top, top + TEXT_HEIGHT)
  end
end

local function setValue(row, value)
  if row.shown ~= value then
    row.shown = value
    row.value:setText(value)
  end
end

local function update(info)
  local round = currentRound(info.controller)
  local now = Engine.CurrentGameTime()
  if round > 0 and round ~= info.round then
    -- A restart begins at the first round again
    if not info.round or round < info.round then
      info.began = now
    end
    info.round = round
    info.roundBegan = now
  end

  local visible = info.round ~= nil and Engine.DvarBool(nil, "trapshack_zombieInfo") and not hudHidden(info.controller)
  if visible ~= info.visible then
    info.visible = visible
    info.panel:beginAnimation("keyframe", FADE_MS, false, false, CoD.TweenType.Linear)
    info.panel:setAlpha(visible and 1 or 0)
  end
  if not visible then
    return
  end

  -- Nothing to show until the host's game has told us
  local left = Engine.DvarInt(nil, "trapshack_zombiesLeft") or -1
  local known = left >= 0
  if known ~= info.known then
    info.known = known
    info.left.name:setAlpha(known and 1 or 0)
    info.left.value:setAlpha(known and 1 or 0)
    local first = known and 1 or 0
    placeRow(info.roundTime, first)
    placeRow(info.gameTime, first + 1)
    info.panel:setTopBottom(true, false, TOP, TOP + 2 * PADDING + (first + 2) * ROW_HEIGHT)
  end
  if known then
    setValue(info.left, tostring(left))
  end
  setValue(info.roundTime, clock(now - info.roundBegan))
  setValue(info.gameTime, clock(now - info.began))
end

local function createInfo(root, controller)
  local panel = LUI.UIElement.new()
  panel:setLeftRight(true, false, LEFT, LEFT + WIDTH)
  panel:setTopBottom(true, false, TOP, TOP)
  panel:setAlpha(0)
  root:addElement(panel)

  local back = LUI.UIImage.new()
  back:setLeftRight(true, true, 0, 0)
  back:setTopBottom(true, true, 0, 0)
  back:setRGB(0, 0, 0)
  back:setAlpha(0.5)
  panel:addElement(back)

  local edge = LUI.UIImage.new()
  edge:setLeftRight(true, false, 0, 2)
  edge:setTopBottom(true, true, 0, 0)
  edge:setRGB(0.9, 0.04, 0.08)
  panel:addElement(edge)

  local info = { controller = controller, panel = panel, visible = false }
  info.left = createRow(panel, "Zombies left")
  info.roundTime = createRow(panel, "This round")
  info.gameTime = createRow(panel, "Whole game")
  placeRow(info.left, 0)

  -- On the UI root, as timers don't run inside the hidden panel
  root:addElement(LUI.UITimer.newElementTimer(POLL_MS, false, function()
    update(info)
  end))
  root.trapshackZombieInfo = info
end

-- One is enough on a split screen, everyone plays the same round
local controller = Engine.GetPrimaryController()
local root = LUI.roots["UIRoot" .. controller]
if root and not root.trapshackZombieInfo then
  createInfo(root, controller)
end
