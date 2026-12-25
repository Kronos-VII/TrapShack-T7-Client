-- The notes of TrapShack: "Could not join", "Invite sent" and so on. The
-- game's own cut off everything after a few words.
local root = LUI.roots.UIRootFull or LUI.roots.UIRoot0
if not root or CoD.TrapShackNote then
  return
end

local WIDTH = 400
local TEXT_LEFT = 74
local TEXT_WIDTH = WIDTH - TEXT_LEFT - 18
local BOTTOM = -60
local TITLE_SIZE = 21
local LINE_SIZE = 20
local LINE_STEP = 23
local FADE = 180
local STEP = 100
local WAITING = 2600 -- how long a note stays when another one waits

local TITLE_FONT = "trapshack_font_bold"
local TEXT_FONT = "fonts/RefrigeratorDeluxe-Regular.ttf"
-- The bold one has no Cyrillic, Arabic or Asian letters.
local spoken = string.lower(tostring(Engine.GetLanguage and Engine.GetLanguage() or ""))
for _, name in ipairs({ "russian", "arabic", "japanese", "chinese", "korean" }) do
  if string.find(spoken, name, 1, true) then
    TITLE_FONT = TEXT_FONT
  end
end

local LINEAR = CoD.TweenType.Linear
local waiting = {}
local shown = nil
local timer = nil

local function widthOf(words)
  local plain = string.gsub(words, "%^%d", "")
  local narrow = select(2, string.gsub(plain, "[iljtfrI1%.,:;'!%(%) ]", ""))
  local wide = select(2, string.gsub(plain, "[mwMW@]", ""))
  return (narrow * 0.22 + wide * 0.52 + (#plain - narrow - wide) * 0.36) * LINE_SIZE
end

local function split(description)
  local lines = {}
  for paragraph in string.gmatch(description .. "\n", "([^\n]*)\n") do
    local line = ""
    for word in string.gmatch(paragraph, "%S+") do
      local longer = line == "" and word or line .. " " .. word
      if line ~= "" and widthOf(longer) > TEXT_WIDTH then
        lines[#lines + 1] = line
        line = word
      else
        line = longer
      end
    end
    if line ~= "" then
      lines[#lines + 1] = line
    end
  end
  return lines
end

local function box(parent, left, right, top, bottom, red, green, blue, alpha)
  local image = LUI.UIImage.new()
  image:setLeftRight(true, false, left, right)
  image:setTopBottom(true, false, top, bottom)
  image:setRGB(red, green, blue)
  image:setAlpha(alpha or 1)
  parent:addElement(image)
  return image
end

local function text(parent, content, font, size, top, shade)
  local element = LUI.UIText.new()
  element:setLeftRight(true, false, TEXT_LEFT, WIDTH + 200)
  element:setTopBottom(true, false, top, top + size)
  element:setTTF(font)
  element:setRGB(shade, shade, shade)
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_LEFT)
  element:setAlignment(Enum.LUIAlignment.LUI_ALIGNMENT_TOP)
  element:setText(content)
  parent:addElement(element)
end

local function build(note)
  local lines = split(note.description)
  local height = math.max(64, 40 + #lines * LINE_STEP + 10)
  local card = LUI.UIElement.new()
  card.id = "TrapShackNote"
  card:setLeftRight(false, false, -WIDTH / 2, WIDTH / 2)
  card:setTopBottom(false, true, BOTTOM - height, BOTTOM)
  card:setPriority(9999)
  card:setAlpha(0)
  box(card, -1, WIDTH + 1, -1, height + 1, 0.28, 0.05, 0.07)
  box(card, 0, WIDTH, 0, height, 0.035, 0.035, 0.043, 0.97)
  box(card, 0, 4, 0, height, 0.898, 0.035, 0.078)
  local icon = box(card, 19, 59, height / 2 - 20, height / 2 + 20, 1, 1, 1)
  icon:setImage(RegisterImage(note.icon))
  text(card, note.title, TITLE_FONT, TITLE_SIZE, 10, 0.97)
  for index, line in ipairs(lines) do
    text(card, line, TEXT_FONT, LINE_SIZE, 16 + index * LINE_STEP, 0.78)
  end
  return card
end

local function fade(card, alpha)
  card:beginAnimation("keyframe", FADE, false, false, LINEAR)
  card:setAlpha(alpha)
end

local function step()
  if shown then
    shown.age = shown.age + STEP
    local stay = #waiting > 0 and math.min(WAITING, shown.stay) or shown.stay
    if not shown.leaving and shown.age >= stay then
      shown.leaving = shown.age
      fade(shown.card, 0)
    elseif shown.leaving and shown.age - shown.leaving > FADE then
      shown.card:close()
      shown = nil
    end
  end
  if not shown then
    local note = table.remove(waiting, 1)
    if not note then
      timer:close()
      timer = nil
      return
    end
    shown = note
    shown.age = 0
    shown.card = build(note)
    root:addElement(shown.card)
    fade(shown.card, 1)
  end
end

function CoD.TrapShackNote(title, description, icon)
  local last = waiting[#waiting] or shown
  if last and not last.leaving and last.title == title and last.description == description then
    last.age = 0
    return
  end
  waiting[#waiting + 1] = {
    title = title,
    description = description,
    icon = icon,
    -- Longer ones take longer to read.
    stay = math.max(4000, math.min(9000, 2500 + 60 * #description)),
  }
  if timer then
    return
  end
  timer = LUI.UITimer.newElementTimer(STEP, false, function()
    local ok, problem = pcall(step)
    if not ok then
      print("TrapShack note: " .. tostring(problem))
      waiting = {}
      shown = nil
      timer:close()
      timer = nil
    end
  end)
  root:addElement(timer)
end
