-- Westfarthing supplies panel, profiles and fallback in this block.
local paths = require("default.hypr.paths")
local function flag(name)
  local file = io.open(paths.state_home .. "/omarchy/toggles/hypr/internal-monitor-" .. name .. ".lua", "r")
  if file then file:close() return true end
  return false
end
local closed = flag("clamshell") or o.shell_succeeds("omarchy-hw-laptop-closed")
local canMirror = not closed and not flag("disable")
for _, m in ipairs(hl.get_monitors()) do
  local p = profiles[m.description]
  if p and p.mode == 2 then canMirror = false end
end
local function apply(output, mode, position)
  local mirror = mode == 1 and canMirror
  hl.monitor({ output = output, mode = "preferred", scale = 1,
    position = mirror and "auto" or position, mirror = mirror and panel or "" })
end
if fallback ~= 0 then
  -- Never apply the projector fallback to its own source.
  hl.monitor({ output = panel, mirror = "" })
  apply("", fallback == 1 and 1 or 0, "auto")
end
for description, p in pairs(profiles) do
  apply("desc:" .. description, p.mode, p.position)
end

-- Only turn off a panel once a real independent screen is available.
local function externalOnly()
  for _, m in ipairs(hl.get_monitors()) do
    local p = profiles[m.description]
    if p and (p.mode == 2 or (closed and p.lid == 1)) and not m.is_mirror and m.name ~= panel then
      if hl.get_monitor(panel) then hl.monitor({ output = panel, disabled = true }) end
      return
    end
  end
end
local function settled()
  if #hl.get_monitors() == 0 then return end
  hl.timer(externalOnly, { type = "oneshot", timeout = 150 })
end
hl.on("hyprland.start", settled)
hl.on("config.reloaded", settled)
hl.on("monitor.added", settled)
-- Omarchy's clamshell watcher restores the panel on unplug.
local function onClose()
  for _, m in ipairs(hl.get_monitors()) do
    local p = profiles[m.description]
    if p and p.lid == 2 then
      hl.exec_cmd("omarchy-hw-laptop-closed && systemctl suspend")
      return
    end
  end
end
for _, p in pairs(profiles) do
  if p.lid == 2 then
    for _, switch in ipairs({"Lid Switch", "Apple SMC power/lid events", "cros_ec_buttons", "gpio-keys"}) do
      o.bind("switch:on:" .. switch, nil, onClose, { locked = true })
    end
    break
  end
end
