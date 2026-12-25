-- Opens the private game lobby of the mode picked in the launcher, with the
-- picked map if there is one.
if not CoD.isFrontend then
  return
end

local LOBBIES = {
  mp = "MPLobbyOnlineCustomGame",
  zm = "ZMLobbyOnlineCustomGame",
  cp = "CPLobbyOnline",
}

local lobby = LOBBIES[Engine.DvarString(nil, "trapshack_mode")]
if lobby == nil then
  return
end

local CHECK_EVERY = 400
local GIVE_UP_AFTER = 150 -- checks, one minute
local checks = 0
local lastMenu = nil
local timer = nil

local function isWorkshopMap(map)
  Engine.Mods_Lists_UpdateUsermaps()
  local count = Engine.Mods_Lists_GetInfoEntriesCount(LuaEnums.USERMAP_BASE_PATH)
  local entries = count > 0 and Engine.Mods_Lists_GetInfoEntries(LuaEnums.USERMAP_BASE_PATH, 0, count) or {}
  for index = 0, #entries do
    if entries[index] and entries[index].internalName == map then
      return true
    end
  end
  return false
end

local function pickMap()
  local map = Engine.DvarString(nil, "trapshack_map")
  Engine.SetDvar("trapshack_map", "")
  if map == nil or map == "" then
    return
  end
  local controller = Engine.GetPrimaryController()
  local fromWorkshop = isWorkshopMap(map)
  if not fromWorkshop and not Engine.IsMapValid(map) then
    return
  end
  SetMap(controller, map, false)
  if fromWorkshop and not Engine.IsUsingMods() then
    LuaUtils.Mods_LoadMod("usermaps")
  end
end

local function stop()
  Engine.SetDvar("trapshack_mode", "")
  if timer ~= nil then
    timer:close()
    timer = nil
  end
end

timer = LUI.UITimer.newElementTimer(CHECK_EVERY, false, function()
  local menu = LobbyData.GetLobbyNav()
  local current = LobbyData:UITargetFromId(menu)
  checks = checks + 1
  local arrived = current ~= nil and current.name == lobby
  -- Give the lobby a moment to pick its own map first.
  if arrived and menu ~= lastMenu then
    lastMenu = menu
    return
  end
  if checks > GIVE_UP_AFTER or arrived then
    stop()
    if arrived then
      local ok, problem = pcall(pickMap)
      if not ok then
        print("TrapShack start: " .. tostring(problem))
      end
    end
    return
  end
  if current ~= nil and current.name == "Main" then
    -- The title screen is still loading at first and ignores the key then.
    if checks % 4 == 0 then
      Engine.Exec(nil, "trapshack_skip_title")
    end
  elseif current ~= nil and menu == lastMenu then
    -- The menu has settled, go one further.
    Engine.LobbyVM_CallFunc("GoTowards", {
      controller = Engine.GetPrimaryController(),
      navToMenu = lobby,
    })
  end
  lastMenu = menu
end)
LUI.roots.UIRootFull:addElement(timer)
