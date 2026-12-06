-- the attract mode first, then a game (docs/37): play_inputs.lua's play with the first coin at frame 9,600 (start at
-- 9,700) and its cheats from 10,200 - a player who lets the demos run before he starts
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, start = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local b1, b2 = field(":P1_P2", "P1 Button 1"), field(":P1_P2", "P1 Button 2")
local up, down, left, right = field(":P1_P2", "P1 Up"), field(":P1_P2", "P1 Down"), field(":P1_P2", "P1 Left"), field(":P1_P2", "P1 Right")
local function set(f, v) if f then f:set_value(v) end end
local fr = 0
_G.f_play = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  local on = fr >= 9000
  set(coin, (on and fr % 3000 >= 600 and fr % 3000 < 606) and 1 or 0)
  set(start, (on and fr % 3000 >= 700 and fr % 3000 < 706) and 1 or 0)
  set(b1, (on and fr % 8 < 4) and 1 or 0)
  set(b2, (on and fr % 600 < 120) and 1 or 0)
  local ph = (fr // 180) % 4
  set(up, (on and ph == 0) and 1 or 0); set(down, (on and ph == 2) and 1 or 0)
  set(right, (on and (fr // 60) % 8 ~= 7) and 1 or 0); set(left, (on and (fr // 60) % 8 == 7) and 1 or 0)
  if fr > 10200 and not (_G.cap_nopoke and _G.cap_nopoke(fr)) then mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80); mem:write_u8(0xE2855, 0x38) end
end)
