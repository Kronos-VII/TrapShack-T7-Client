-- Settings rows for dvars that hold a number.
--
-- The stock rows read every dvar as a whole number and fall back to the first
-- option when the value isn't listed. Moving over such a row then saves that
-- first option, so the player loses a value they set somewhere else.

local function sameNumber(a, b)
  return math.abs(a - b) < 0.001
end

local function currentNumber(dvarName)
  return tonumber(Engine.DvarString(nil, dvarName))
end

local function withCurrentValue(options, current)
  local list = {}
  local found = false
  for _, option in ipairs(options) do
    local selected = sameNumber(option.value, current)
    found = found or selected
    table.insert(list, { name = option.option, value = option.value, default = option.default, selected = selected })
  end
  if not found then
    local label = string.format("%.2f", current):gsub("%.?0+$", "")
    table.insert(list, { name = label .. " (Custom)", value = current, selected = true })
    table.sort(list, function(a, b)
      return a.value < b.value
    end)
  end
  return list
end

-- Takes the same arguments as CoD.OptionsUtility.CreateDvarSettings. `onChange`
-- is optional and only runs when the player picks another value.
function TrapShackNumberSetting(controller, name, description, id, dvarName, options, onChange)
  local current = currentNumber(dvarName)
  if not current then
    return CoD.OptionsUtility.CreateDvarSettings(
      controller,
      name,
      description,
      id,
      dvarName,
      options,
      nil,
      function(_, optionModel)
        UpdateInfoModels(optionModel)
      end
    )
  end

  local function pick(_, optionModel)
    UpdateInfoModels(optionModel)
    local before = currentNumber(dvarName)
    if before and sameNumber(before, optionModel.value) then
      return
    end
    Engine.SetDvar(dvarName, optionModel.value)
    if onChange then
      onChange(dvarName, optionModel.value)
    end
  end

  local list = withCurrentValue(options, current)
  DataSources[id] = DataSourceHelpers.ListSetup(id, function()
    local items = {}
    for index, option in ipairs(list) do
      table.insert(items, {
        models = { text = option.name },
        properties = {
          title = name,
          desc = description,
          value = option.value,
          default = option.default,
          action = pick,
          selectIndex = option.selected,
          loopEdges = false,
          first = index == 1 or nil,
          last = index == #list or nil,
          showChangeIndicator = function(properties)
            return properties.default ~= true
          end,
        },
      })
    end
    return items
  end)

  return {
    models = { name = name, desc = description, optionsDatasource = id },
    properties = { revert = function() end },
  }
end
