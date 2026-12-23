-- Puts our own camos, calling cards and emblem pictures in front of the others in their menus.
-- What they are and look like is listed in data/armory.
if not DataSources then
  return
end

local function value(model, name)
  local part = model and Engine.GetModel(model, name)
  return part and Engine.GetModelValue(part)
end

local function hasOurName(text)
  return type(text) == "string" and string.sub(text, 1, 10) == "TRAPSHACK_"
end

local function isOurCamo(model)
  return hasOurName(value(model, "name"))
end

-- Cards and emblem pictures carry only their number.
local function isOurNumber(table, name)
  return function(model)
    local id = value(model, name)
    return id ~= nil and hasOurName(Engine.TableLookup(nil, table, 1, tostring(id), 4))
  end
end

local function oursFirst(source, isOurs)
  if not source or source.trapshackOrder or not source.prepare or not source.getItem or not source.getCount then
    return
  end
  source.trapshackOrder = true
  local prepare, getItem, getCount = source.prepare, source.getItem, source.getCount

  source.prepare = function(controller, list, ...)
    list.trapshackOrder = nil
    return prepare(controller, list, ...)
  end

  source.getItem = function(controller, list, index, ...)
    local count = getCount(list)
    local order = list.trapshackOrder
    if not order or #order ~= count then
      local ours, others = {}, {}
      for i = 1, count do
        local to = isOurs(getItem(controller, list, i)) and ours or others
        to[#to + 1] = i
      end
      for _, i in ipairs(others) do
        ours[#ours + 1] = i
      end
      order = ours
      list.trapshackOrder = order
    end
    return getItem(controller, list, order[index] or index, ...)
  end
end

oursFirst(DataSources.GunsmithWeaponOptions, isOurCamo)
oursFirst(DataSources.WeaponOptions, isOurCamo)
oursFirst(DataSources.CallingCardsDefault, isOurNumber("gamedata/emblems/backgrounds.csv", "iconId"))
oursFirst(DataSources.EmblemIconList, isOurNumber("gamedata/emblems/emblemicons.csv", "iconID"))

-- Our ready-made emblems. The game keeps its twelve in a list with room for more, so ours go behind them
-- and it lists them itself. Emblems are only ever copied out of this list: it is no part of anybody's profile.
local Emblems = CoD.CraftUtility and CoD.CraftUtility.Emblems
local READY_MADE = Enum.StorageFileType and Enum.StorageFileType.STORAGE_DEFAULT_EMBLEMS
if not Emblems or not Emblems.ParseDDL or not READY_MADE or Emblems.trapshackEmblems then
  return
end
Emblems.trapshackEmblems = true

local emblems = require("emblems")
-- The first number after the game's own, and the highest place any of those has in the list.
local FIRST, HIGHEST = 12, 40

local function write(record, values)
  for name, number in pairs(values) do
    record[name]:set(number)
  end
end

local function fill(controller)
  local root = CoD.CraftUtility.GetDDLRoot(controller, READY_MADE)
  for i, emblem in ipairs(emblems) do
    local slot = root.emblemList[FIRST + i - 1]
    if slot.isUsed:get() ~= 1 then
      for l, layer in ipairs(emblem.layers) do
        write(slot.emblem.layerInfo.layer[l - 1], {
          icon = layer[1] + 1, -- 0 is an empty layer
          red = layer[2], green = layer[3], blue = layer[4], alpha = 255,
          red1 = layer[5], green1 = layer[6], blue1 = layer[7], alpha1 = 255,
          gradientFill = 50, gradientAngle = 90, -- from the top to the bottom
          posx = 512, posy = 512, scalex = 510, scaley = 510,
          materialId = layer[8] and layer[8] + 1 or 0, -- 0 is none
          materialScaleX = 128, materialScaleY = 128,
        })
      end
      -- The text EM_ and this is what it is called.
      slot.emblemName:set(emblem.name)
      slot.sortIndex:set(HIGHEST + 1 + #emblems - i)
      slot.isUsed:set(1)
    end
  end
end

local filled = false
local parse = Emblems.ParseDDL
Emblems.ParseDDL = function(controller, storage, ...)
  if storage == READY_MADE then
    filled = pcall(fill, controller)
  end
  return parse(controller, storage, ...)
end

-- The game goes through this many.
local getAllowed = Emblems.GetTotalAllowedEmblems
Emblems.GetTotalAllowedEmblems = function(controller, storage, ...)
  local count = getAllowed(controller, storage, ...)
  if storage == READY_MADE and filled and count == FIRST then
    return count + #emblems
  end
  return count
end
