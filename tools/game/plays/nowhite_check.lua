-- docs/37: the blink's phase bit (bit 2 of the player's [bp+77h], 0xE2867) set before each frame: 1393h then always
-- takes the ship's own palette. NW=1: with the poke; INV=1: with INVULNERABLE's pokes. Palette 21 entry 6 logged.
local frame = 0
local sp = manager.machine.devices[":maincpu"].spaces["program"]
local nw, inv = os.getenv("NW") ~= nil, os.getenv("INV") ~= nil
local ports = manager.machine.ioport.ports
local coin, start = ports[":COINS_DSW3"].fields["Coin 1"], ports[":COINS_DSW3"].fields["1 Player Start"]
local hist = {}
local nwhite, nown = 0, 0
_G.tw = sp:install_read_tap(0x13BA, 0x13BB, "w", function(o, d, m) if m & 0xff00 ~= 0 and frame >= 1302 then nwhite = nwhite + 1 end end)
_G.to = sp:install_read_tap(0x13AA, 0x13AB, "o", function(o, d, m) if m & 0xff ~= 0 and frame >= 1302 then nown = nown + 1 end end)
_G.f = emu.add_machine_frame_notifier(function()
  frame = frame + 1
  coin:set_value((frame >= 600 and frame < 606) and 1 or 0); start:set_value((frame >= 700 and frame < 706) and 1 or 0)
  if frame >= 1300 then
    if inv then sp:write_u8(0xE286A, 0x60); sp:write_u8(0xE27FD, 0x80) end
    if nw then sp:write_u8(0xE2867, sp:read_u8(0xE2867) | 4) end
  end
  if frame >= 1430 and frame < 2600 then
    local p; for k, v in pairs(manager.machine.palettes) do p = v end
    local c = 0; for a = 0xF8800, 0xF8FFE, 2 do if sp:read_u16(a) & 0x7fff == 0x7fff then c = c + 1 end end
    hist[c] = (hist[c] or 0) + 1
  end
  if frame == 2600 then local t = "" for c, n in pairs(hist) do t = t .. string.format(" %d:%d", c, n) end
    print(string.format("RESULT nw=%s inv=%s: 13BB (white) %d, 13AA (own) %d;%s; timer %02x flag %02x lives %02x", tostring(nw), tostring(inv), nwhite, nown, t, sp:read_u8(0xE286A), sp:read_u8(0xE27FD), sp:read_u8(0xE229A))); manager.machine:exit() end
end)
