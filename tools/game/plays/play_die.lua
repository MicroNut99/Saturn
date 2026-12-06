-- a player's deaths (docs/37): a coin every 30 s to frame 20,000 and a start every 10 s (continues), the cheats from
-- frame 1,200 to 7,000 only (a score for the table), then the ship as it is: lives lost, CONTINUE taken and let run
-- out, GAME OVER, the name entry
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, start = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local b1, b2 = field(":P1_P2", "P1 Button 1"), field(":P1_P2", "P1 Button 2")
local up, down, left, right = field(":P1_P2", "P1 Up"), field(":P1_P2", "P1 Down"), field(":P1_P2", "P1 Left"), field(":P1_P2", "P1 Right")
local function set(f, v) if f then f:set_value(v) end end
local fr = 0
local st = io.open(os.getenv("STATE_OUT") or "state.txt", "w")
_G.f_play = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  set(coin, (fr < 20000 and fr % 1800 >= 600 and fr % 1800 < 606) and 1 or 0)
  set(start, (fr % 600 >= 100 and fr % 600 < 106) and 1 or 0)
  set(b1, (fr % 8 < 4) and 1 or 0)
  set(b2, (fr % 600 < 120) and 1 or 0)
  local ph = (fr // 180) % 4
  set(up, ph == 0 and 1 or 0); set(down, ph == 2 and 1 or 0)
  set(right, (fr // 60) % 8 ~= 7 and 1 or 0); set(left, (fr // 60) % 8 == 7 and 1 or 0)
  if fr > 1200 and fr < 7000 then mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80); mem:write_u8(0xE2855, 0x38) end
  if fr % 30 == 0 then st:write(string.format("%d %02x %02x %02x\n", fr, mem:read_u8(0xE229D), mem:read_u8(0xE21D7), mem:read_u8(0xE003D))); st:flush() end
end)
