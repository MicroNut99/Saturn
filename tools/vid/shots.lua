-- shots.lua: MAME pictures at set frames (SHOTS="f1,f2,..."), a coin at COIN, start at START (frames)
local shots = {}
for f in string.gmatch(os.getenv("SHOTS") or "", "%d+") do shots[tonumber(f)] = true end
local coin, start = tonumber(os.getenv("COIN") or "-1"), tonumber(os.getenv("START") or "-1")
local port = manager.machine.ioport
local function field(tag, name) for _, p in pairs(port.ports) do for n, f in pairs(p.fields) do if n == name then return f end end end end
local fc, fs = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local frame = 0
_G.fsub = emu.add_machine_frame_notifier(function()
  frame = frame + 1
  if fc then fc:set_value((frame >= coin and frame < coin + 8) and 1 or 0) end
  if fs then fs:set_value((frame >= start and frame < start + 8) and 1 or 0) end
  if shots[frame] then manager.machine.video:snapshot() end
end)
