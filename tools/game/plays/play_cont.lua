-- CONTINUE taken, as a player does (docs/37): the cheats to frame 13,500 (a score for the table), then the ship as it
-- is; at each CONTINUE count (the game's state 4, the byte at E229D) a start after 1.5 s - every second time a coin
-- first (the count with CREDIT 0) - to frame 22,000; after that nothing: the count runs out, GAME OVER, the name entry
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, start = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local b1, b2 = field(":P1_P2", "P1 Button 1"), field(":P1_P2", "P1 Button 2")
local up, down, left, right = field(":P1_P2", "P1 Up"), field(":P1_P2", "P1 Down"), field(":P1_P2", "P1 Left"), field(":P1_P2", "P1 Right")
local function set(f, v) if f then f:set_value(v) end end
local fr, in4, n4 = 0, 0, 0
local st = io.open(os.getenv("STATE_OUT") or "state.txt", "w")
_G.f_play = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  local s = mem:read_u8(0xE229D)
  if s == 4 then in4 = in4 + 1; if in4 == 1 then n4 = n4 + 1 end else in4 = 0 end
  local c, t = (fr >= 600 and fr < 606), (fr >= 700 and fr < 706)
  if fr < 22000 and s == 4 then
    if n4 % 2 == 0 then          -- a coin first, then the start
      if in4 >= 40 and in4 < 46 then c = true end
      if in4 >= 100 and in4 < 106 then t = true end
    else
      if in4 >= 90 and in4 < 96 then t = true end
    end
  end
  if fr < 20000 and fr % 2400 >= 1500 and fr % 2400 < 1506 then c = true end   -- (credits for the starts without a coin)
  set(coin, c and 1 or 0); set(start, t and 1 or 0)
  -- (the buttons not held through the count: a press there makes it run faster)
  set(b1, (s ~= 4 and fr % 8 < 4) and 1 or 0)
  set(b2, (s ~= 4 and fr % 600 < 120) and 1 or 0)
  local ph = (fr // 180) % 4
  set(up, ph == 0 and 1 or 0); set(down, ph == 2 and 1 or 0)
  set(right, (fr // 60) % 8 ~= 7 and 1 or 0); set(left, (fr // 60) % 8 == 7 and 1 or 0)
  if fr > 1200 and fr < 13500 then mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80); mem:write_u8(0xE2855, 0x38) end
  if fr % 30 == 0 then st:write(string.format("%d %02x %02x %02x\n", fr, s, mem:read_u8(0xE21D7), mem:read_u8(0xE003D))); st:flush() end
end)
