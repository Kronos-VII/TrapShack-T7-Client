-- Workshop maps by the name their maker gave them, and not by their file name.
if not CoD.isFrontend or not MapNameToLocalizedMapName then
  return
end

local names = {}
local known = -1

local function readNames()
  local count = Engine.Mods_Lists_GetInfoEntriesCount(LuaEnums.USERMAP_BASE_PATH)
  if count == known then
    return
  end
  known = count
  names = {}
  local entries = count > 0 and Engine.Mods_Lists_GetInfoEntries(LuaEnums.USERMAP_BASE_PATH, 0, count) or {}
  for index = 0, #entries do
    local entry = entries[index]
    if entry and entry.name and entry.name ~= "" then
      names[tostring(entry.ugcName)] = entry.name
      names[tostring(entry.internalName)] = entry.name
    end
  end
end

local original = MapNameToLocalizedMapName
MapNameToLocalizedMapName = function(map, ...)
  local words = original(map, ...)
  -- The game puts a character that does not show at each end of its words.
  if type(words) == "string" and string.match(words, "%w.*%w") == tostring(map) then
    pcall(readNames)
    return names[tostring(map)] or words
  end
  return words
end
