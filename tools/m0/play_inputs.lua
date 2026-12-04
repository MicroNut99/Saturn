-- the play shared by the step-1 scripts: a coin and start, fire, the stick swept, the cheats from frame 1200
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, start = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local b1, b2 = field(":P1_P2", "P1 Button 1"), field(":P1_P2", "P1 Button 2")
local up, down, left, right = field(":P1_P2", "P1 Up"), field(":P1_P2", "P1 Down"), field(":P1_P2", "P1 Left"), field(":P1_P2", "P1 Right")
local function set(f, v) if f then f:set_value(v) end end
local fr = 0
local nopoke = tonumber(os.getenv("NOPOKE_FROM") or "0")   -- (step 2's captures) no pokes from this frame on: MAME's
                                                          -- writes between frames are not in the CPU's own history
_G.f_play = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  set(coin, (fr % 3000 >= 600 and fr % 3000 < 606) and 1 or 0)
  set(start, (fr % 3000 >= 700 and fr % 3000 < 706) and 1 or 0)
  set(b1, (fr % 8 < 4) and 1 or 0)
  set(b2, (fr % 600 < 120) and 1 or 0)
  local ph = (fr // 180) % 4
  set(up, ph == 0 and 1 or 0); set(down, ph == 2 and 1 or 0)
  set(right, (fr // 60) % 8 ~= 7 and 1 or 0); set(left, (fr // 60) % 8 == 7 and 1 or 0)
  if fr > 1200 and (nopoke == 0 or fr < nopoke) and not (_G.cap_nopoke and _G.cap_nopoke(fr)) then mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80); mem:write_u8(0xE2855, 0x38) end
end)
