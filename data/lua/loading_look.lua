-- The TrapShack loading screen: the picture of the map with its name, the mode
-- and a tip. Runs right after the game's own loading menu is defined; that menu
-- is used as it is and only dressed, so that it keeps working in every mode.
if not CoD.Loading or TrapShackLoadingLook then
  return
end

local FONT = "trapshack_font_bold"
-- It has no Cyrillic, Arabic or Asian letters, the game's own does.
local spoken = string.lower(tostring(Engine.GetLanguage and Engine.GetLanguage() or ""))
for _, name in ipairs({ "russian", "arabic", "japanese", "chinese", "korean" }) do
  if string.find(spoken, name, 1, true) then
    FONT = "fonts/RefrigeratorDeluxe-Regular.ttf"
  end
end
local SMALL = "fonts/default.ttf"
local RED = { 0.898, 0.035, 0.078 }
local WHITE = { 0.95, 0.95, 0.95 }
local GREY = { 0.72, 0.72, 0.74 }
local LEFT = 64

local function nothing() end

local function hide(element)
  if element then
    element:setAlpha(0)
    element.setAlpha = nothing
  end
end

local function each(parent, visit)
  local child = parent and parent:getFirstChild()
  while child do
    local after = child:getNextSibling()
    visit(child, tostring(child.menuName or child.id))
    child = after
  end
end

local function imageOf(element)
  local ok, name = pcall(element.getImageName, element)
  return ok and tostring(name) or ""
end

local function text(parent, font, color, content, top, size, left)
  local element = LUI.UIText.new()
  element:setLeftRight(true, true, left or LEFT, -LEFT)
  element:setTopBottom(false, true, top, top + size)
  element:setTTF(font)
  element:setRGB(color[1], color[2], color[3])
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_LEFT)
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_TOP)
  element:setText(content)
  parent:addElement(element)
  return element
end

local function picture(parent, name)
  local element = LUI.UIImage.new()
  element:setImage(RegisterImage("trapshack_ui_" .. name))
  element:setMaterial(LUI.UIImage.GetCachedMaterial("ui_normal"))
  parent:addElement(element)
  return element
end

local function upper(value)
  return string.upper(tostring(value or ""))
end

local function mapTitle()
  local map = Engine.GetCurrentMap()
  local name = CoD.GetMapValue(map, "mapName")
  return upper(name and Engine.Localize(name) or map)
end

local function modeTitle()
  if CoD.isCampaign then
    return "CAMPAIGN"
  elseif CoD.isZombie then
    return "ZOMBIES"
  end
  local mode = Engine.DvarString(nil, "ui_gametype")
  local ok, name = pcall(Engine.StructTableLookupString, "game_types", "name", mode, "name_ref_caps")
  if ok and name and name ~= "" then
    return upper(Engine.Localize(name))
  end
  return "MULTIPLAYER"
end

-- The card at the start of the match says the same.
TrapShackMatchInfo = { map = mapTitle, mode = modeTitle }

local function bestRound(controller)
  local ok, round = pcall(function()
    local maps = Engine.GetPlayerStats(controller).PlayerStatsByMap
    return maps[Engine.GetCurrentMap()].stats.HIGHEST_ROUND_REACHED.StatValue:get()
  end)
  return ok and tonumber(round) or 0
end

-- The bar of the game itself, as it knows how far loading is.
local function placeBar(bar)
  bar:setLeftRight(true, true, LEFT, -LEFT)
  bar:setTopBottom(false, true, -46, -42)
  bar:setRGB(RED[1], RED[2], RED[3])
  bar.setLeftRight, bar.setTopBottom, bar.setRGB = nothing, nothing, nothing
end

-- The players and the bar come a moment later than the menu itself.
local function dressOverlay(menu, overlay)
  overlay.tsDressed = true
  -- They bring a blurred map picture, the sharp one replaces it.
  local name = CoD.GetMapValue(Engine.GetCurrentMap(), "loadingImage")
  if name and name ~= "" then
    local map = LUI.UIImage.new()
    map:setImage(RegisterImage(name))
    -- Fills screens of any shape without stretching.
    local wide = 640
    local ok, left, top, right, bottom = pcall(menu.getRect, menu)
    if ok and left and bottom > top then
      wide = math.max(640, 360 * (right - left) / (bottom - top))
    end
    map:setLeftRight(false, false, -wide, wide)
    map:setTopBottom(false, false, -wide * 9 / 16, wide * 9 / 16)
    map:addElementBefore(menu.tsCard)
  end
  each(overlay, function(child, id)
    if id == "LUIImage" or id == "FE_TitleNumBrdr" or id == "TeamIconAndNameWidgetElemSide" then
      hide(child)
    elseif id == "LoadingScreenHeaderFooter" then
      local seen = false
      each(child, function(part, name)
        if name == "LUIImage" and imageOf(part) == "uie_wipe" and not seen then
          seen = true
          placeBar(part)
        else
          hide(part)
        end
      end)
    end
  end)
end

-- Zombies and Campaign have the bar in the menu itself.
local function placeContainer(container, above)
  container:completeAnimation()
  container:setLeftRight(true, true, LEFT, -LEFT)
  container:setTopBottom(false, true, -46, -42)
  container:setAlpha(1)
  container:setPriority(above:getPriority() + 1)
  container.setAlpha, container.beginAnimation = nothing, nothing
  container.setLeftRight, container.setTopBottom = nothing, nothing
  local seen = false
  each(container, function(part)
    if imageOf(part) == "uie_wipe" and not seen then
      seen = true
      part:setLeftRight(true, true, 0, 0)
      part:setTopBottom(true, true, 0, 0)
      part:setRGB(RED[1], RED[2], RED[3])
      part.setLeftRight, part.setTopBottom, part.setRGB = nothing, nothing, nothing
    else
      hide(part)
    end
  end)
end

local function dress(menu, controller)
  TrapShackMatchInfo.loading, TrapShackMatchInfo.shown = true, false
  LUI.OverrideFunction_CallOriginalSecond(menu, "close", function()
    TrapShackMatchInfo.loading = false
  end)
  -- A cinematic is a loading screen of its own.
  local movie = false
  each(menu, function(_, id)
    movie = movie or id == "MovieSubtitles"
  end)
  if movie then
    return
  end

  local card = LUI.UIElement.new()
  card:setLeftRight(true, true, 0, 0)
  card:setTopBottom(true, true, 0, 0)
  card.id = "TrapShackLoading"

  local shade = picture(card, "loading_shade")
  shade:setLeftRight(true, true, 0, 0)
  shade:setTopBottom(true, true, 0, 0)

  local track = LUI.UIImage.new()
  track:setLeftRight(true, true, LEFT, -LEFT)
  track:setTopBottom(false, true, -46, -42)
  track:setRGB(1, 1, 1)
  track:setAlpha(0.14)
  card:addElement(track)

  local logo = picture(card, "logo")
  logo:setLeftRight(false, true, -LEFT - 190, -LEFT)
  logo:setTopBottom(true, false, 34, 34 + 190 * 391 / 990)

  text(card, FONT, RED, "//", -198, 30)
  text(card, FONT, GREY, modeTitle(), -198, 30, LEFT + 26)
  local title = text(card, FONT, WHITE, mapTitle(), -172, 74, LEFT - 2)
  title:setLetterSpacing(1)

  local tip = CoD.Loading.GetDidYouKnowString and CoD.Loading.GetDidYouKnowString()
  if tip then
    text(card, SMALL, GREY, tip, -84, 20)
  end
  local round = CoD.isZombie and bestRound(controller) or 0
  if round > 0 then
    local best = text(card, FONT, WHITE, "BEST ROUND  " .. round, -112, 26)
    best:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_RIGHT)
  end
  menu:addElement(card)
  menu.tsCard = card

  local function settle()
    each(menu, function(child, id)
      if id == "loadingBarContainer" and not child.tsPlaced and (CoD.isZombie or CoD.isCampaign) then
        child.tsPlaced = true
        placeContainer(child, card)
      end
      if string.find(id, "^LoadingScreenOverlay") and not child.tsDressed then
        dressOverlay(menu, child)
        child:setPriority(card:getPriority() + 1)
      end
    end)
  end
  settle()
  menu:addElement(LUI.UITimer.newElementTimer(16, false, settle))
end

TrapShackLoadingLook = function(menu, controller)
  local ok, problem = pcall(dress, menu, controller)
  if not ok then
    print("TrapShack loading: " .. tostring(problem))
  end
end
