-- Loads the Lua files of a generated Rack Extension with a stand-in for the jbox API and checks that they
-- agree with each other: every hdgui_2D widget has a node in device_2D, every widget value / socket exists in
-- motherboard_def, every rt_input_setup path exists, every ui_text has a text, every image has a file.
-- Usage: lua check_project.lua <project folder>

local root = assert(arg[1], "usage: lua check_project.lua <project folder>")
local errors = {}
local function fail(msg) errors[#errors + 1] = msg end

local function load_env(file, env)
  setmetatable(env, { __index = _G })
  local chunk, err = loadfile(root .. "/" .. file, "t", env)
  if not chunk then error(err) end
  chunk()
  return env
end

-- jbox stand-in: constructors return their argument tagged with a type
local ui_texts = {}
local function ctor(kind) return function(t) t = t or {}; t.__type = kind; return t end end
local jbox = setmetatable({
  ui_text = function(s) ui_texts[#ui_texts + 1] = s; return { __type = "ui_text", text = s } end,
  UI_TEXT_ON = "on", UI_TEXT_OFF = "off",
}, { __index = function(_, k) return ctor(k) end })

-- motherboard_def.lua
local routing = {}
for _, k in ipairs({ "add_stereo_audio_routing_pair", "add_stereo_effect_routing_hint", "add_stereo_audio_routing_target",
                     "add_stereo_instrument_routing_hint", "set_effect_auto_bypass_routing", "add_mono_audio_routing_target",
                     "add_mono_instrument_routing_hint", "add_cv_routing_target" }) do
  jbox[k] = function(t) routing[#routing + 1] = t end
end
-- document_owner properties are in a local table: find them through jbox.property_set
local props = {}
jbox.property_set = function(t)
  for _, owner in pairs(t) do
    for name, p in pairs(owner.properties or {}) do props[name] = p end
  end
  return t
end
local mb = load_env("motherboard_def.lua", { jbox = jbox })

local paths = {}
for name in pairs(props) do paths["/custom_properties/" .. name] = true end
for _, kind in ipairs({ "audio_inputs", "audio_outputs", "cv_inputs", "cv_outputs" }) do
  for name in pairs(mb[kind] or {}) do
    paths["/" .. kind .. "/" .. name] = true
    paths["/" .. kind .. "/" .. name .. "/connected"] = true
    if kind == "cv_inputs" then paths["/" .. kind .. "/" .. name .. "/value"] = true end
  end
end
-- what Reason adds itself, for the type of device
local info = load_env("info.lua", {})
paths["/note_states/*"] = true
if info.device_type == "creative_fx" or info.device_type == "studio_fx" then paths["/custom_properties/builtin_onoffbypass"] = true end
if info.device_type == "note_player" then
  paths["/environment/player_bypassed"] = true
  if next(mb.audio_outputs or {}) then fail("motherboard_def: a player cannot have audio outputs") end
end
-- a socket is in one routing target, and each channel of a pair is a declared jack
local targets = {}
for _, r in ipairs(routing) do
  if r.signal_type then
    for _, k in ipairs({ "left", "right", "path" }) do
      if r[k] then
        if targets[r[k]] then fail("routing: " .. r[k] .. " is in two targets") end
        targets[r[k]] = true
      end
    end
  end
end
for _, r in ipairs(routing) do
  for _, k in ipairs({ "left", "right", "path", "left_input", "right_input", "left_output", "right_output" }) do
    if r[k] and not paths[r[k]] then fail("routing: unknown " .. r[k]) end
  end
end

-- realtime_controller.lua
local rtc = load_env("realtime_controller.lua", { jbox = jbox })
local notified = {}
for _, p in ipairs(rtc.rt_input_setup.notify) do
  if not paths[p] then fail("rt_input_setup: unknown " .. p) end
  if notified[p] then fail("rt_input_setup: twice " .. p) end
  notified[p] = true
end
-- info.lua agrees with itself and with what is notified
if info.auto_create_note_lane and not info.accepts_notes then fail("info: a note lane without notes") end
if info.accepts_notes and os.getenv("RECREATE_WIRED") and not notified["/note_states/*"] then fail("rt_input_setup: no notes") end
if info.supports_patches then
  local h = io.open(root .. "/Resources" .. (info.default_patch or "/?"), "rb")
  if not h then fail("info: no default patch") else
    local xml = h:read("a"); h:close()
    if not xml:find('deviceProductID="' .. info.product_id .. '"', 1, true) then fail("default patch: product id") end
    if not xml:find('deviceVersion="' .. info.version_number .. '"', 1, true) then fail("default patch: version") end
    for name in xml:gmatch('<Value property="([^"]+)"') do
      if not props[name] then fail("default patch: unknown property " .. name) end
    end
  end
end

-- texts.lua
local texts = load_env("Resources/English/texts.lua", {}).texts
for _, s in ipairs(ui_texts) do
  if not texts[s] then fail("texts: missing " .. s) end
end

-- device_2D.lua / hdgui_2D.lua
local d2d = load_env("GUI2D/device_2D.lua", {})
local hd = load_env("GUI2D/hdgui_2D.lua", { jbox = jbox })
local function file_exists(f) local h = io.open(f, "rb"); if h then h:close() return true end return false end
local display = nil
if file_exists(root .. "/display.lua") then
  display = load_env("display.lua", { jbox = jbox, jbox_display = {} })
  if display.format_version ~= "1.0" then fail("display.lua: format_version") end
end

-- every jack has its socket on the back panel (and nowhere else)
local sockets = {}
for _, w in ipairs(hd.back_widgets or {}) do if w.socket then sockets[w.socket] = true end end
for _, kind in ipairs({ "audio_inputs", "audio_outputs", "cv_inputs", "cv_outputs" }) do
  for name in pairs(mb[kind] or {}) do
    if not sockets["/" .. kind .. "/" .. name] then fail("hdgui_2D: no socket for /" .. kind .. "/" .. name) end
  end
end
for _, panel in ipairs({ "front", "back", "folded_front", "folded_back" }) do
  local nodes = d2d[panel]
  if nodes then
    for node, def in pairs(nodes) do
      for _, img in ipairs(def) do
        if img.path and not file_exists(root .. "/GUI2D/" .. img.path .. ".png") then
          fail("device_2D " .. panel .. "." .. node .. ": no image " .. img.path)
        end
      end
    end
    for _, w in ipairs(hd[panel .. "_widgets"] or {}) do
      local node = w.graphics and w.graphics.node
      if not nodes[node] then fail("hdgui_2D " .. panel .. ": no node " .. tostring(node)) end
      if w.value and not paths[w.value] then fail("hdgui_2D " .. panel .. ": unknown value " .. w.value) end
      if w.__type == "radio_button" then
        -- an index for each step of its property, and an image with 2 frames
        local p = props[(w.value or ""):match("^/custom_properties/(.+)$") or ""]
        if not p or not p.steps then fail("hdgui_2D " .. panel .. ": " .. node .. " is not on a stepped property")
        elseif type(w.index) ~= "number" or w.index < 0 or w.index >= p.steps then
          fail("hdgui_2D " .. panel .. ": " .. node .. ": index " .. tostring(w.index))
        end
        if not nodes[node] or nodes[node][1].frames ~= 2 then fail("device_2D " .. panel .. "." .. node .. ": not 2 frames") end
      end
      if w.socket and not paths[w.socket] then fail("hdgui_2D " .. panel .. ": unknown socket " .. w.socket) end
      for _, v in ipairs(w.values or {}) do
        if not paths[v] then fail("hdgui_2D " .. panel .. ": unknown display value " .. v) end
      end
      if w.draw_function then
        if not display then fail("hdgui_2D " .. panel .. ": " .. w.draw_function .. " but no display.lua")
        elseif type(display[w.draw_function]) ~= "function" then
          fail("display.lua: no function " .. w.draw_function)
        end
      end
    end
  end
end

if #errors > 0 then
  for _, e in ipairs(errors) do io.stderr:write(e, "\n") end
  os.exit(1)
end
print("ok")
