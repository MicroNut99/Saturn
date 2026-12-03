-- R-Type Leo Saturn step 1: what the arcade does each frame, in MAME, through the whole game
-- per frame: the area (E21D7), the game's state (E229D), the CPU's writes to VRAM / palette / sprite RAM, the sprite
-- list's length (F9000) and the sprites drawn; every 8 frames the tile codes in VRAM; per area the unique tile and
-- sprite-tile codes. The CPU's busy cycles come from the debugger (debug.log: S = the main loop starts, E = it waits).
local OUT = os.getenv("OUT") or "m1"
local log = io.open(OUT .. "_frames.txt", "w")
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local function field(p, n) return ports[p] and ports[p].fields[n] end
local coin, start = field(":COINS_DSW3", "Coin 1"), field(":COINS_DSW3", "1 Player Start")
local b1, b2 = field(":P1_P2", "P1 Button 1"), field(":P1_P2", "P1 Button 2")
local up, down, left, right = field(":P1_P2", "P1 Up"), field(":P1_P2", "P1 Down"), field(":P1_P2", "P1 Left"), field(":P1_P2", "P1 Right")
local START_AREA = tonumber(os.getenv("AREA") or "0")
local END = tonumber(os.getenv("END") or "60000")
local fr = 0
local vw, pw, sw, splen = 0, 0, 0, 0
_G.t1 = mem:install_write_tap(0xD0000, 0xDFFFF, "vram", function(o, d, m) vw = vw + 1 end)
_G.t2 = mem:install_write_tap(0xF8800, 0xF8FFF, "pal", function(o, d, m) pw = pw + 1 end)
_G.t3 = mem:install_write_tap(0xF8000, 0xF87FF, "spr", function(o, d, m) sw = sw + 1 end)
_G.t4 = mem:install_write_tap(0xF9000, 0xF9001, "sprc", function(o, d, m) splen = d & 0xff end)
local area_tiles, area_spr, area_frames = {}, {}, {}
local function set(f, v) if f then f:set_value(v) end end
local cur_area = -1
_G.f = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  if fr == 2 then
    local d = manager.machine.debugger
    d:command('bpset 30794,1,{printf "S %d %d",totalcycles,frame; g}')
    d:command('bpset 30787,1,{printf "E %d %d",totalcycles,frame; g}')
    d:command("go")
  end
  -- the play: a coin and start, fire, the stick swept; the cheats from 1200 (as tools/m0/play.lua)
  set(coin, (fr % 3000 >= 600 and fr % 3000 < 606) and 1 or 0)
  set(start, (fr % 3000 >= 700 and fr % 3000 < 706) and 1 or 0)
  set(b1, (fr % 8 < 4) and 1 or 0)
  set(b2, (fr % 600 < 120) and 1 or 0)
  local ph = (fr // 180) % 4
  set(up, ph == 0 and 1 or 0); set(down, ph == 2 and 1 or 0)
  set(right, (fr // 60) % 8 ~= 7 and 1 or 0); set(left, (fr // 60) % 8 == 7 and 1 or 0)
  if fr > 1200 then mem:write_u8(0xE229A, 6); mem:write_u8(0xE286A, 0x60); mem:write_u8(0xE27FD, 0x80); mem:write_u8(0xE2855, 0x38) end
  if START_AREA > 0 and fr < 3000 and mem:read_u8(0xE21D7) == 0 then mem:write_u8(0xE21D7, START_AREA) end
  local area, st = mem:read_u8(0xE21D7), mem:read_u8(0xE229D)
  if st ~= 1 and st ~= 9 then area = -1 end           -- not in play: the title, the demo's frames, an area's end
  if area ~= cur_area then cur_area = area end
  -- sprites: the list's entries, each x_multi * y_multi 16x16 tiles
  local nspr, ntile = 0, 0
  local n = math.min(splen > 0 and ((0x100 - splen) & 0xff) or 256, 256)
  for i = 0, n - 1 do
    local a = 0xF8000 + i * 8
    local w0, w1 = mem:read_u16(a), mem:read_u16(a + 2)
    if w0 ~= 0 or w1 ~= 0 then
      nspr = nspr + 1
      local xm, ym = 1 << ((w0 >> 11) & 3), 1 << ((w0 >> 9) & 3)
      ntile = ntile + xm * ym
      if area >= 0 then
        area_spr[area] = area_spr[area] or {}
        for x = 0, xm - 1 do for y = 0, ym - 1 do area_spr[area][(w1 + 8 * x + y) & 0xffff] = true end end
      end
    end
  end
  local ntiles = -1
  if area >= 0 and fr % 8 == 0 then
    area_tiles[area] = area_tiles[area] or {}
    local t = area_tiles[area]
    for a = 0xD0000, 0xDFFFF, 4 do t[mem:read_u16(a)] = true end
  end
  if area >= 0 then area_frames[area] = (area_frames[area] or 0) + 1 end
  log:write(string.format("%d %d %d %d %d %d %d %d\n", fr, area, st, vw, pw, sw, nspr, ntile))
  vw, pw, sw = 0, 0, 0
  if fr == END or area == 6 then
    local s = io.open(OUT .. "_areas.txt", "w")
    for a = 0, 6 do if area_frames[a] then
      local nt, ns = 0, 0
      for _ in pairs(area_tiles[a] or {}) do nt = nt + 1 end
      for _ in pairs(area_spr[a] or {}) do ns = ns + 1 end
      s:write(string.format("area %d frames %d bg_tiles %d spr_tiles %d\n", a, area_frames[a], nt, ns))
    end end
    s:close(); log:close(); manager.machine:exit()
  end
end)
