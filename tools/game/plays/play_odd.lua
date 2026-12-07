-- the start on an odd frame (docs/40): a coin at 600, 1 Player Start at 645 - the launch scene has two forms, by the
-- frame the start comes on, and every other play starts on an even one. Then play_inputs' play with the cheats, to
-- ODD_END. ODD_2P=1: two coins and 2 Players Start, both ships.
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local two = os.getenv("ODD_2P") == "1"
local START = tonumber(os.getenv("ODD_START") or "645")
local QUIET = os.getenv("ODD_QUIET") == "1"   -- (no button, no direction to 700 frames past the start: the launch scene as a player leaves it)
local coin, coin2 = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "Coin 2")
local start = field(":COINS_DSW3", two and "2 Players Start" or "1 Player Start")
local f = {}
for _, pl in ipairs({"P1", "P2"}) do f[pl] = {} for _, k in ipairs({"Button 1", "Button 2", "Up", "Down", "Left", "Right"}) do f[pl][k] = field(":P1_P2", pl .. " " .. k) end end
local function set(x, v) if x then x:set_value(v) end end
local fr = 0
_G.f_play = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  set(coin, (fr >= 600 and fr < 606) and 1 or 0); set(coin2, (two and fr >= 620 and fr < 626) and 1 or 0)
  set(start, (fr >= START and fr < START + 6) and 1 or 0)
  for i, pl in ipairs({"P1", "P2"}) do
    if (i == 1 or two) and not (QUIET and fr < START + 700) then
      local g = fr + (i - 1) * 90
      set(f[pl]["Button 1"], (g % 8 < 4) and 1 or 0); set(f[pl]["Button 2"], (g % 600 < 120) and 1 or 0)
      local ph = (g // 180) % 4
      set(f[pl]["Up"], ph == 0 and 1 or 0); set(f[pl]["Down"], ph == 2 and 1 or 0)
      set(f[pl]["Right"], (g // 60) % 8 ~= 7 and 1 or 0); set(f[pl]["Left"], (g // 60) % 8 == 7 and 1 or 0)
    end
  end
  if os.getenv("ODD_INV") == "1" then      -- (docs/41: the game's own switch - bit 7 of E0000: a hit does not kill)
    if fr > 1200 then mem:write_u8(0xE0000, mem:read_u8(0xE0000) | 0x80); mem:write_u8(0xE2855, 0x38) end
  elseif fr > 1200 then
    mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80)
    if two then mem:write_u8(0xE229B, 6); mem:write_u8(0xE28EA, 0x60); mem:write_u8(0xE287D, 0x80) end
  end
end)
