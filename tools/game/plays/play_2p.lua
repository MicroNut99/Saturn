-- two players (docs/25): coins at 600 and 610, 2 Players Start at 700; P1 as play_inputs, P2 its mirror; both
-- invulnerable with lives held (no MAXIMUM POWER) from frame 1200 - the graphics player 2 draws
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, coin2, start2 = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "Coin 2"), field(":COINS_DSW3", "2 Players Start")
local f = {}
for _, pl in ipairs({"P1", "P2"}) do f[pl] = {} for _, k in ipairs({"Button 1", "Button 2", "Up", "Down", "Left", "Right"}) do f[pl][k] = field(":P1_P2", pl .. " " .. k) end end
local function set(x, v) if x then x:set_value(v) end end
local fr = 0
_G.f_play = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  local m = fr % 3000
  set(coin, (m >= 600 and m < 606) and 1 or 0); set(coin2, (m >= 620 and m < 626) and 1 or 0)
  set(start2, (m >= 700 and m < 706) and 1 or 0)
  for i, pl in ipairs({"P1", "P2"}) do
    local g = fr + (i - 1) * 90
    set(f[pl]["Button 1"], (g % 8 < 4) and 1 or 0); set(f[pl]["Button 2"], (g % 600 < 120) and 1 or 0)
    local ph = (g // 180) % 4
    set(f[pl]["Up"], ph == 0 and 1 or 0); set(f[pl]["Down"], ph == 2 and 1 or 0)
    set(f[pl]["Right"], (g // 60) % 8 ~= 7 and 1 or 0); set(f[pl]["Left"], (g // 60) % 8 == 7 and 1 or 0)
  end
  if fr > 1200 then
    mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80)
    mem:write_u8(0xE229B, 6); mem:write_u8(0xE28EA, 0x60); mem:write_u8(0xE287D, 0x80)
  end
end)
