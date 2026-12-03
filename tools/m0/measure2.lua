-- R-Type Leo Saturn step 1, pass 2: the video ports and the line of each write (raster splits), the tiles each layer
-- shows (from its page, width and scroll at the frame's end) and the sprites on screen, through the same play
local OUT = os.getenv("OUT") or "m2"
local log = io.open(OUT .. "_vis.txt", "w")
local iolog = io.open(OUT .. "_io.txt", "w")
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local iosp = manager.machine.devices[":maincpu"].spaces["io"]
local scr = manager.machine.screens[":screen"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, start = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local b1, b2 = field(":P1_P2", "P1 Button 1"), field(":P1_P2", "P1 Button 2")
local up, down, left, right = field(":P1_P2", "P1 Up"), field(":P1_P2", "P1 Down"), field(":P1_P2", "P1 Left"), field(":P1_P2", "P1 Right")
local END = tonumber(os.getenv("END") or "150000")
local fr = 0
local P = {}           -- the ports' last values
local buf = {}
local splen = 0
local function vpos() return math.floor((scr.frame_period - scr:time_until_pos(0)) / scr.scan_period + 0.5) % 256 end
_G.t1 = iosp:install_write_tap(0x00, 0xFF, "vid", function(o, d, m)
  if o >= 0x80 and o <= 0x9f then P[o] = d & 0xffff; buf[#buf + 1] = string.format("%02x:%04x@%d", o, d & 0xffff, vpos()) end
end)
_G.t4 = mem:install_write_tap(0xF9000, 0xF9001, "sprc", function(o, d, m) splen = d & 0xff end)
local area_bg, area_sp, area_n = {}, {}, {}
local function set(f, v) if f then f:set_value(v) end end
local LY = { {0x98, 0x80, 0x84}, {0x9a, 0x88, 0x8c}, {0x9c, 0x90, 0x94} }   -- master control, y scroll, x scroll
_G.f = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  set(coin, (fr % 3000 >= 600 and fr % 3000 < 606) and 1 or 0)
  set(start, (fr % 3000 >= 700 and fr % 3000 < 706) and 1 or 0)
  set(b1, (fr % 8 < 4) and 1 or 0)
  set(b2, (fr % 600 < 120) and 1 or 0)
  local ph = (fr // 180) % 4
  set(up, ph == 0 and 1 or 0); set(down, ph == 2 and 1 or 0)
  set(right, (fr // 60) % 8 ~= 7 and 1 or 0); set(left, (fr // 60) % 8 == 7 and 1 or 0)
  if fr > 1200 then mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80); mem:write_u8(0xE2855, 0x38) end
  local area, st = mem:read_u8(0xE21D7), mem:read_u8(0xE229D)
  local a = (st == 1 or st == 9) and area or -1
  iolog:write(string.format("%d %d %s\n", fr, a, table.concat(buf, " "))); buf = {}
  -- the tiles on screen: each enabled layer, 41 x 31 tiles from its scroll
  local frame_bg, nbg, layers_on, rs = {}, 0, 0, 0
  for l = 1, 3 do
    local mc = P[LY[l][1]] or 0
    if (mc & 0x10) == 0 then
      layers_on = layers_on + 1
      if (mc & 0x40) ~= 0 then rs = rs + 1 end
      local base, wide = (mc & 3) * 0x2000, (mc & 4) ~= 0
      local sy, sx = P[LY[l][2]] or 0, P[LY[l][3]] or 0
      for ty = 0, 30 do for tx = 0, 40 do
        local x, y = (sx + tx * 8) & 0x3ff, (sy + ty * 8) & 0x1ff
        local w
        if wide then w = (base & 0x4000) | (((y >> 3) & 63) << 8) | (((x >> 3) & 127) << 1)
        else w = base | (((y >> 3) & 63) << 7) | (((x >> 3) & 63) << 1) end
        local code = mem:read_u16(0xD0000 + w * 2)
        if not frame_bg[code] then frame_bg[code] = true; nbg = nbg + 1 end
      end end
    end
  end
  -- the sprites on screen (a parked one has y 0)
  local frame_sp, nsp, nspr = {}, 0, 0
  local n = math.min(splen > 0 and ((0x100 - splen) & 0xff) or 256, 256)
  for i = 0, n - 1 do
    local ad = 0xF8000 + i * 8
    local w0, w1 = mem:read_u16(ad), mem:read_u16(ad + 2)
    local y = 384 - 16 - (w0 & 0x1ff)
    local xm, ym = 1 << ((w0 >> 11) & 3), 1 << ((w0 >> 9) & 3)
    if y + 16 > 0 and y - 16 * (ym - 1) < 256 then
      nspr = nspr + 1
      for x = 0, xm - 1 do for yy = 0, ym - 1 do
        local c = (w1 + 8 * x + yy) & 0xffff
        if not frame_sp[c] then frame_sp[c] = true; nsp = nsp + 1 end
      end end
    end
  end
  if a >= 0 then
    area_bg[a] = area_bg[a] or {}; area_sp[a] = area_sp[a] or {}; area_n[a] = (area_n[a] or 0) + 1
    for c in pairs(frame_bg) do area_bg[a][c] = true end
    for c in pairs(frame_sp) do area_sp[a][c] = true end
  end
  log:write(string.format("%d %d %d %d %d %d %d\n", fr, a, layers_on, rs, nbg, nspr, nsp))
  if fr == END or area == 6 then
    local s = io.open(OUT .. "_areas.txt", "w")
    for k = 0, 5 do if area_n[k] then
      local nb, ns = 0, 0
      for _ in pairs(area_bg[k]) do nb = nb + 1 end
      for _ in pairs(area_sp[k]) do ns = ns + 1 end
      s:write(string.format("area %d frames %d bg_tiles_seen %d spr_tiles_seen %d\n", k, area_n[k], nb, ns))
    end end
    s:close(); log:close(); iolog:close(); manager.machine:exit()
  end
end)
