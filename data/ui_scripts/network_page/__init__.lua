-- The network page without the rows that say nothing here: the bandwidth of the
-- official servers, and the region and addresses the client keeps to itself.
if not CoD.isFrontend or not DataSources.OptionNetworkSettings then
  return
end

local NOT_SHOWN = {
  MENU_OPTIONS_NETWORK_BANDWIDTH = true,
  MENU_OPTIONS_NETWORK_GEOGRAPHICAL_REGION = true,
  MENU_OPTIONS_NETWORK_EXTERNAL_IP = true,
  MENU_OPTIONS_NETWORK_INTERNAL_IP = true,
}

local prepare = DataSources.OptionNetworkSettings.prepare
DataSources.OptionNetworkSettings.prepare = function(controller, list, filter)
  prepare(controller, list, filter)
  local rows = list[list.customDataSourceHelper]
  if not rows then
    return
  end
  for index = #rows, 1, -1 do
    local name = rows[index].model and Engine.GetModel(rows[index].model, "name")
    if name and NOT_SHOWN[Engine.GetModelValue(name)] then
      table.remove(rows, index)
    end
  end
end

-- Activision cannot help with this client.
local SUPPORT_LINK = "http://support.activision.com/blackops3"
local OUR_LINK = "github.com/Kronos-VII/TrapShack-T7-Client"

local function replaceLink(parent, depth)
  local child = parent:getFirstChild()
  while child do
    if child.id == "LUIText" then
      local ok, words = pcall(child.getText, child)
      if ok and type(words) == "string" then
        if string.find(words, SUPPORT_LINK, 1, true) then
          child:setText(OUR_LINK)
          child.setText = function() end
          local heading = child:getNextSibling()
          if heading and heading.id == "LUIText" then
            heading:setText("Updates and Help")
            heading.setText = child.setText
          end
          return true
        end
      end
    elseif depth < 3 and replaceLink(child, depth + 1) then
      return true
    end
    child = child:getNextSibling()
  end
  return false
end

local create = LUI.createMenu.StartMenu_Options_Network
if create then
  LUI.createMenu.StartMenu_Options_Network = function(controller, ...)
    local menu = create(controller, ...)
    if menu then
      pcall(replaceLink, menu, 0)
    end
    return menu
  end
end
