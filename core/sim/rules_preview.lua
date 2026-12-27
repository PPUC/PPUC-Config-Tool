-- The Lua side of core/sim/RulesPreview: a game's rules in ppuc's simulator
-- (libs/ppuc-lua/sim.lua), read for their modes and shots and played in virtual time. Built into
-- the core; it runs in a state of its own, the rules in the simulator's sandbox.
--
-- Called with the simulator, the files {{name =, text =, kit =}, ...} in the order ppuc loads them,
-- and options; returns the functions the C++ side calls.

local sim, files, opts, where = ...

local problems, seen = {}, {}
local function problem(text)
  text = tostring(text)
  if not seen[text] and #problems < 50 then
    seen[text] = true
    problems[#problems + 1] = text
  end
end

local modes, shots = {}, {}
local s = sim.new{trace = false, ballCount = opts.balls, fastFlipCoils = opts.coils}
local env, p = s.env, s.env.ppuc

-- The simulator keeps "blink" alone; a view needs its times.
local blinks = {}
local blinkLamp, stopBlinkLamp = p.blinkLamp, p.stopBlinkLamp
function p.blinkLamp(n, on, off)
  blinks[n] = {on, off}
  return blinkLamp(n, on, off)
end
function p.stopBlinkLamp(n)
  blinks[n] = nil
  return stopBlinkLamp(n)
end

-- kit.mode and kit.shots.define, wrapped once the kit is loaded: what the rules define, and where.
local function watch(kit)
  if type(kit.mode) == "function" then
    local define = kit.mode
    kit.mode = function(def, ...)
      local at = where(2)
      local m = define(def, ...)
      modes[#modes + 1] = {mode = m, at = at}
      return m
    end
  end
  if type(kit.shots) == "table" and type(kit.shots.define) == "function" then
    local define = kit.shots.define
    kit.shots.define = function(name, def, ...)
      shots[#shots + 1] = {name = name, def = def, at = where(2)}
      return define(name, def, ...)
    end
  end
end

local watched = false
for _, file in ipairs(files) do
  if not file.kit and not watched then
    watched = true
    if type(env.kit) == "table" then watch(env.kit) end
  end
  local chunk, err = load(file.text, "@" .. file.name, "t", env)
  if not chunk then
    problem(err)
  else
    local ok, failed = pcall(chunk)
    if not ok then problem(failed) end
  end
end

local kit = type(env.kit) == "table" and env.kit or {}

local function list(v)
  if v == nil then return {} end
  if type(v) == "table" then return v end
  return {v}
end

local function numbers(v)
  local out = {}
  for _, n in ipairs(list(v)) do
    if math.type(n) == "integer" then out[#out + 1] = n end
  end
  return out
end

-- A text of the rules: as it is, or {en = ..., de = ...} in the wanted language.
local function text(v)
  if type(v) == "table" then v = v[opts.language] or v.en or select(2, next(v)) end
  if type(v) == "string" or type(v) == "number" then return tostring(v) end
  return nil
end

local function colors(v)
  local out = {}
  if type(v) == "string" then return {v} end
  if type(v) ~= "table" then return out end
  local keys = {}
  for k in pairs(v) do keys[#keys + 1] = k end
  table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
  for _, k in ipairs(keys) do
    if type(v[k]) == "string" then out[#out + 1] = v[k] end
  end
  return out
end

local function sortedKeys(t)
  local out = {}
  for k in pairs(t or {}) do out[#out + 1] = k end
  table.sort(out, function(a, b) return tostring(a) < tostring(b) end)
  return out
end

local function plain(v)
  if type(v) == "table" then
    local out = {}
    for _, item in ipairs(v) do
      if type(item) == "table" or type(item) == "function" then return nil end
      out[#out + 1] = tostring(item)
    end
    return #out > 0 and next(v, #v) == nil and table.concat(out, ", ") or nil
  end
  if type(v) == "function" then return nil end
  return tostring(v)
end

local api = {}

function api.describe()
  local out = {modes = {}, shots = {}, usesKit = type(kit.mode) == "function"}
  for _, entry in ipairs(modes) do
    local m = entry.mode
    local tutorial = type(m.tutorial) == "table" and m.tutorial or {}
    local info = {
      name = tostring(m.name), at = entry.at, group = text(m.group), priority = m.priority,
      colors = colors(m.color), title = text(tutorial.title) or text(m.scoreboard),
      text = text(tutorial.text), persistent = m.persistent == true,
      mustComplete = m.mustComplete == true, shots = sortedKeys(m.shotHandlers),
      switches = numbers(sortedKeys(m.switchHandlers)), config = {},
    }
    for _, key in ipairs(sortedKeys(m.config)) do
      local value = plain(m.config[key])
      if value then info.config[#info.config + 1] = {key = tostring(key), value = value} end
    end
    out.modes[#out.modes + 1] = info
  end
  for _, entry in ipairs(shots) do
    local def = type(entry.def) == "table" and entry.def or {}
    out.shots[#out.shots + 1] = {
      name = tostring(entry.name), at = entry.at, switches = numbers(def.switches),
      lamps = numbers(def.lamps), after = numbers(def.after), group = text(def.group),
    }
  end
  return out
end

local function try(what, fn, ...)
  local ok, result = pcall(fn, ...)
  if not ok then problem(result) end
  return ok, result
end

-- One failing callback ends only itself, as in ppuc.
function api.advance(ms)
  local target = s.now + ms
  for _ = 1, 100 do
    if try("timer", s.advance, s, target - s.now) then break end
  end
  s.now = math.max(s.now, target)
  s.pulses, s.log, s.trace, s.giCalls, s.fastFlipCalls = {}, {}, {}, {}, {}
end

function api.startAttract()
  try("attract", s.call, s, "onAttractStart")
end

function api.startGame()
  try("game", s.startGame, s)
end

function api.startMode(name)
  if type(kit.modes) ~= "table" or type(kit.modes.start) ~= "function" then return false end
  try("mode", kit.modes.start, name)
  return api.running(name)
end

function api.running(name)
  if type(kit.modes) ~= "table" or type(kit.modes.running) ~= "function" then return false end
  local ok, running = try("running", kit.modes.running, name)
  return ok and running == true
end

function api.snapshot(mode)
  local out = {now = s.now, score = s.game.scores[1] or 0, inGame = s.game.inGame, lamps = {},
               running = {}, problems = problems}
  if type(kit.modes) == "table" and type(kit.modes.list) == "function" then
    local ok, names = try("list", kit.modes.list)
    if ok then for _, n in ipairs(names) do out.running[#out.running + 1] = tostring(n) end end
  end
  for _, n in ipairs(sortedKeys(s.lamps)) do
    local v = s.lamps[n]
    if math.type(n) == "integer" and v and v ~= 0 then
      local lamp = {number = n, color = s.lampColors[n], own = false}
      if v == "blink" then
        local times = blinks[n] or {}
        lamp.on, lamp.off = tonumber(times[1]) or 250, tonumber(times[2]) or 250
      end
      if mode and type(kit.modes) == "table" and type(kit.modes.lampClaims) == "function" then
        local ok, claims = try("claims", kit.modes.lampClaims, n)
        for _, claim in ipairs(ok and claims or {}) do
          if claim.mode and claim.mode.name == mode then lamp.own = true end
        end
      end
      out.lamps[#out.lamps + 1] = lamp
    end
  end
  return out
end

return api
