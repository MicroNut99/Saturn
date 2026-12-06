-- R-Type Leo Saturn step 3 (docs/14): the video state for the picture's checker, from MAME. For each window
-- (CAP_LIST="f1,f2,..." frames, CAP_FRAMES frames each, CAP_DIR/<f>/): at the window's start the whole video state
-- (VRAM D0000-DFFFF, sprite RAM and palette F8000-F8FFF, the sprite buffer, the registers) -> start.bin; then every
-- video write with the beam's line (vpos) -> writes.bin; at each frame's end MAME's picture (320 x 240, xRGB) ->
-- frame_<n>.rgb. The play is play_inputs.lua's (its pokes: none in a window).
dofile(os.getenv("PLAY") or "play_inputs.lua")
local NF = tonumber(os.getenv("CAP_FRAMES") or "4")
local ROOT = os.getenv("CAP_DIR") or "vcap"
local WIN = {}
for f in string.gmatch(os.getenv("CAP_LIST") or "3700", "%d+") do WIN[#WIN + 1] = { tonumber(f), ROOT .. "/" .. f } end
local wi = 1
local N0, DIR = WIN[1][1], WIN[1][2]
-- (CAP_POKE=1: the play's pokes go on inside a window; CAP_NOPIC=1: no frame_<n>.rgb - a long window for satconv's
-- caches, m92ref M92_NOPIC=1: docs/37)
local POKE, NOPIC = os.getenv("CAP_POKE") ~= nil, os.getenv("CAP_NOPIC") ~= nil
_G.cap_nopoke = function(fr) if POKE then return false end for _, w in ipairs(WIN) do if fr >= w[1] - 1 and fr <= w[1] + NF then return true end end return false end
local cpu = manager.machine.devices[":maincpu"]
local mem = cpu.spaces["program"]
local iosp = cpu.spaces["io"]
local scr = manager.machine.screens[":screen"]
-- the sprite buffer (MAME's buffered sprite RAM: a copy of the live RAM made at the DMA write, F9008) and the registers
-- this script follows itself, as the driver does
local sbuf = {} for i = 0, 0x3ff do sbuf[i] = 0 end
local regs = {} for i = 0, 0x1f do regs[i] = 0 end         -- ports 0x80-0x9f (16 words; 32 written, the last 16 zero)
local sctl = {} for i = 0, 7 do sctl[i] = 0 end            -- F9000-F900F
local vctl = 0
local wlog = nil
local function w16(f, v) f:write(string.pack("<I2", v & 0xffff)) end
local LT = scr.frame_period / 256     -- (a line: the screen is 512 x 256; this MAME's Lua has no vpos - from the time to line 0)
local function vpos() local p = 256 - scr:time_until_pos(0, 0) / LT; return math.floor(p * 512 + 0.5) % (256 * 512) end
local function logw(kind, a, d, m)   -- kind 1 VRAM, 2 sprite RAM / palette, 3 port, 4 sprite control, 5 video control
  if wlog then wlog:write(string.pack("<I4I2I4I2I2", vpos(), kind, a, d & 0xffff, m & 0xffff)) end   -- (beam: line * 512 + x)
end
_G.t1 = mem:install_write_tap(0xD0000, 0xDFFFF, "vram", function(o, d, m) logw(1, o, d, m) end)
_G.t2 = mem:install_write_tap(0xF8000, 0xF8FFF, "sprpal", function(o, d, m) logw(2, o, d, m) end)
_G.t3 = mem:install_write_tap(0xF9000, 0xF900F, "sprctl", function(o, d, m)
  logw(4, o, d, m)
  local i = (o - 0xF9000) >> 1
  sctl[i] = (sctl[i] & ~m) | (d & m)
  if i == 4 then for k = 0, 0x3ff do sbuf[k] = mem:read_u16(0xF8000 + 2 * k) end end
end)
_G.t4 = mem:install_write_tap(0xF9800, 0xF9801, "vidctl", function(o, d, m) logw(5, o, d, m); vctl = (vctl & ~m) | (d & m) end)
_G.t5 = iosp:install_write_tap(0x80, 0x9F, "pfw", function(o, d, m)
  logw(3, o, d, m)
  local i = (o - 0x80) >> 1
  regs[i] = (regs[i] & ~m) | (d & m)
end)
local function start_dump()
  local f = io.open(DIR .. "/start.bin", "wb")
  for a = 0xD0000, 0xDFFFF, 2 do w16(f, mem:read_u16(a)) end
  for a = 0xF8000, 0xF8FFF, 2 do w16(f, mem:read_u16(a)) end
  for k = 0, 0x3ff do w16(f, sbuf[k]) end
  for i = 0, 0x1f do w16(f, regs[i]) end
  for i = 0, 7 do w16(f, sctl[i]) end
  w16(f, vctl)
  f:close()
end
local fr = 0
_G.f_cap = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  if fr == N0 then
    start_dump()
    wlog = io.open(DIR .. "/writes.bin", "wb")
  elseif fr > N0 and fr <= N0 + NF then
    wlog:write(string.pack("<I4I2I4I2I2", 0xffffffff, 0, fr - N0, 0, 0)); wlog:flush()     -- (a frame's end)
    if not NOPIC then
    local px, w, h = scr:pixels()
    local f = io.open(string.format("%s/frame_%d.rgb", DIR, fr - N0), "wb"); f:write(string.pack("<I2I2", w, h)); f:write(px); f:close()
    end
    if fr == N0 + NF then
      wlog:close(); wlog = nil
      wi = wi + 1
      if wi > #WIN then manager.machine:exit() else N0, DIR = WIN[wi][1], WIN[wi][2] end
    end
  end
end)
