-- Opens the private game lobby of the mode picked in the launcher.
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
  if checks > GIVE_UP_AFTER or (current ~= nil and current.name == lobby) then
    stop()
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
