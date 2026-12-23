-- A short card with the map and the mode when a match begins.
--
-- UI scripts run twice per match: while it loads, and again on the first
-- snapshot. Only the second run shows the card.
if CoD.isFrontend or CoD.isCampaign then
  return
end
if not Engine.DvarBool(nil, "trapshack_matchIntro") then
  return
end

local STAY = 3000
local FADE = 350
local GIVE_UP = 90000 -- somebody who never picks a class needs no card
local STEP = 100

local FONT = "trapshack_font_bold"
-- It has no Cyrillic, Arabic or Asian letters, the game's own does.
local spoken = string.lower(tostring(Engine.GetLanguage and Engine.GetLanguage() or ""))
for _, name in ipairs({ "russian", "arabic", "japanese", "chinese", "korean" }) do
  if string.find(spoken, name, 1, true) then
    FONT = "fonts/RefrigeratorDeluxe-Regular.ttf"
  end
end
local LINEAR = CoD.TweenType.Linear

local function open(root, name)
  local child = root:getFirstChild()
  while child do
    if child.menuName and string.find(string.lower(child.menuName), name, 1, true) then
      return true
    end
    child = child:getNextSibling()
  end
  return false
end

local function text(parent, color, content, left, top, size)
  local element = LUI.UIText.new()
  element:setLeftRight(true, false, left, left + 900)
  element:setTopBottom(true, false, top, top + size)
  element:setTTF(FONT)
  element:setRGB(color[1], color[2], color[3])
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_LEFT)
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_TOP)
  element:setText(content)
  parent:addElement(element)
  return element
end

local function newCard()
  local info = TrapShackMatchInfo
  local card = LUI.UIElement.new()
  card.id = "TrapShackMatchIntro"
  card:setLeftRight(true, false, 64, 964)
  card:setTopBottom(false, false, 60, 170)
  card:setAlpha(0)

  local shade = LUI.UIImage.new()
  shade:setLeftRight(true, false, -200, 640)
  shade:setTopBottom(true, false, -40, 150)
  shade:setImage(RegisterImage("trapshack_ui_soft_shade"))
  shade:setMaterial(LUI.UIImage.GetCachedMaterial("ui_normal"))
  card:addElement(shade)

  local bar = LUI.UIImage.new()
  bar:setLeftRight(true, false, 0, 5)
  bar:setTopBottom(true, false, 4, 104)
  bar:setRGB(0.898, 0.035, 0.078)
  card:addElement(bar)

  text(card, { 0.898, 0.035, 0.078 }, "//", 22, 0, 30)
  text(card, { 0.8, 0.8, 0.82 }, info.mode(), 48, 0, 30)
  text(card, { 0.97, 0.97, 0.97 }, info.map(), 20, 28, 76)
  return card
end

local function fade(element, alpha)
  element:beginAnimation("keyframe", FADE, false, false, LINEAR)
  element:setAlpha(alpha)
end

local root = LUI.roots.UIRoot0
if not root or not TrapShackMatchInfo or TrapShackMatchInfo.shown then
  return
end
TrapShackMatchInfo.shown = true

local waited, shown = 0, nil
local timer = nil
timer = LUI.UITimer.newElementTimer(STEP, false, function()
  local ok, problem = pcall(function()
    waited = waited + STEP
    if shown then
      shown.left = shown.left - STEP
      if shown.left == FADE or shown.left == FADE - FADE % STEP then
        fade(shown.card, 0)
      elseif shown.left <= -STEP then
        shown.card:close()
        timer:close()
      end
    elseif waited > GIVE_UP then
      timer:close()
    elseif TrapShackMatchInfo.loading then
      waited = 0
    elseif waited > 400 and not open(root, "chooseclass") and not open(root, "changeteam") then
      shown = { card = newCard(), left = STAY + FADE }
      root:addElement(shown.card)
      fade(shown.card, 1)
    end
  end)
  if not ok then
    print("TrapShack match intro: " .. tostring(problem))
    timer:close()
  end
end)
root:addElement(timer)
