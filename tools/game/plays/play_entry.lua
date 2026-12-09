-- docs/58: a game over with a score for the table (lives held to frame 40,000), then button 1 pressed 4 frames every 90
-- frames on the entry - each press a letter, the fifth ends it. Run as an -autoboot_script; writes ne.txt.
-- name entry test: lives held to 40,000 (a score for the table), then game over; on the entry (E3822 = 60h)
-- button 1 pressed for 4 frames every 90 frames, as the Saturn build's A does. Log a line a frame in state 5.
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, start = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local b1, b2 = field(":P1_P2", "P1 Button 1"), field(":P1_P2", "P1 Button 2")
local up, down, left, right = field(":P1_P2", "P1 Up"), field(":P1_P2", "P1 Down"), field(":P1_P2", "P1 Left"), field(":P1_P2", "P1 Right")
local function set(f, v) if f then f:set_value(v) end end
local fr, e0 = 0, nil
local lg = io.open("ne.txt", "w")
local MODE = os.getenv("NE_MODE") or "press"
_G.f_play = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  local s = mem:read_u8(0xE229D)
  local c, t = (fr >= 600 and fr < 606), (fr >= 700 and fr < 706)
  set(coin, c and 1 or 0); set(start, t and 1 or 0)
  if s == 5 then
    local ph = mem:read_u8(0xE3822)
    if ph == 0x60 and not e0 then e0 = fr end
    local p = false
    if e0 then local d = fr - e0; if d >= 60 and d % 90 < 4 and d < 60 + 90 * 6 then p = true end end
    set(b1, p and 1 or 0); set(b2, 0); set(up, 0); set(down, 0); set(left, 0); set(right, 0)
    local b = {} for a = 0xE3890, 0xE38AF do b[#b+1] = string.format("%02x", mem:read_u8(a)) end
    lg:write(string.format("%d s%d ph%02x b1=%d %s\n", fr, s, ph, p and 1 or 0, table.concat(b, " "))); lg:flush()
    if e0 and fr - e0 > 60 + 90 * 8 then manager.machine:exit() end
    return
  end
  if e0 then lg:write(string.format("%d s%d left state 5\n", fr, s)); lg:flush(); manager.machine:exit() end
  set(b1, (s ~= 4 and fr % 8 < 4) and 1 or 0)
  set(b2, (s ~= 4 and fr % 600 < 120) and 1 or 0)
  local ph = (fr // 180) % 4
  set(up, ph == 0 and 1 or 0); set(down, ph == 2 and 1 or 0)
  set(right, (fr // 60) % 8 ~= 7 and 1 or 0); set(left, (fr // 60) % 8 == 7 and 1 or 0)
  if fr > 1200 and fr < 40000 then mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80); mem:write_u8(0xE2855, 0x38) end
  if fr % 1000 == 0 then lg:write(string.format("%d s%02x\n", fr, s)); lg:flush() end
  if fr > 70000 then manager.machine:exit() end
end)
