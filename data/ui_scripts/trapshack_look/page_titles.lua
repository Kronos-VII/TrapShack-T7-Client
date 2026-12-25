-- The lettering of our menus and the titles of the game's own pages, in the
-- menus and during a match.
-- Our font has no Cyrillic, Arabic or Asian letters, the game's own does.
local PLAIN = { "russian", "arabic", "japanese", "chinese", "korean" }
-- Note: "for x in pairs(t)" with one name does nothing in the game's Lua, "in next, t" works.
local BOLD, REGULAR = "trapshack_font_bold", "trapshack_font_regular"
local spoken = string.lower(tostring(Engine.GetLanguage and Engine.GetLanguage() or ""))
for _, name in ipairs(PLAIN) do
  if string.find(spoken, name, 1, true) then
    BOLD, REGULAR = "fonts/RefrigeratorDeluxe-Regular.ttf", "fonts/default.ttf"
  end
end

local function hideForGood(element)
  if element and not element.tsHidden then
    element.tsHidden = true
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

-- The only titles the game writes in small letters.
local CAPITALS = { ["Music Tracks"] = true, Network = true }

-- The game puts a character that does not show at each end of translated words.
local function inCapitals(words)
  if type(words) == "string" and CAPITALS[string.match(words, "%w.*%w")] then
    return string.upper(words)
  end
  return words
end

-- Some titles are only filled in after the page has opened.
local function capitalize(title)
  if title.tsCapitals then
    return
  end
  title.tsCapitals = true
  local setText = title.setText
  title.setText = function(self, words, ...)
    return setText(self, inCapitals(words), ...)
  end
  local ok, words = pcall(title.getText, title)
  if ok and inCapitals(words) ~= words then
    title:setText(words)
  end
end

-- The title of every page: our letters, straight, without the blue machinery
-- and the flicker around them.
local function styleHeader(parent, depth, inTitle)
  local child = parent:getFirstChild()
  local found = inTitle
  while child do
    local id = tostring(child.id)
    if string.find(id, "^cac_3dTitle") then
      flatten(child)
      found = styleHeader(child, depth + 1, true)
    elseif inTitle then
      if id == "LUIText" then
        child:setTTF(BOLD)
        child:setLetterSpacing(0) -- some are squeezed for the game's wide letters
        capitalize(child)
      end
      if id == "FE_3dTitleInternal" or string.find(id, "^TextBox") then
        styleHeader(child, depth + 1, true)
      elseif id == "LUIText" then
        styleHeader(child, depth + 1, true)
      elseif id == "FE_3dTitleFeatureIcon" then
        -- The picture of the mode and its name, on some pages.
        flatten(child)
      elseif id == "LUIImage" or string.find(id, "^FE_Title") or string.find(id, "^fxGlitch") then
        hideForGood(child)
      end
    elseif depth < 3 then
      if string.find(id, "Frame") or string.find(id, "Background") then
        if styleHeader(child, depth + 1, false) then
          found = true
        end
      end
    end
    child = child:getNextSibling()
  end
  return found
end

return {
  bold = BOLD,
  regular = REGULAR,
  hideForGood = hideForGood,
  flatten = flatten,
  -- Whether the menu is a page, one with a title.
  style = function(menu)
    return styleHeader(menu, 0, false)
  end,
}
