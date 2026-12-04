-- R-Type Leo Saturn (docs/17): the whole run of step 1 (play_inputs.lua) logged for the game build's PC check.
-- GLOG_EV  (ev.bin): 12-byte records "<BBHHHI": kind, port / vector, data, mask, line, frame
--   kind 0 I/O read, 1 I/O write, 2 interrupt entry (the vector table read; data = the IP it returns to, mask = PS),
--   4 MAME's frame end (play_inputs' pokes come there)
-- GLOG_SNAP (a pipe to snaphash): at each interrupt entry (each kind-2 record, in their order) the registers, page E,
--   VRAM and page F8 (sprites, palette).
-- GLOG_END: the last frame (66,700: the run's end).
dofile(os.getenv("PLAY") or "play_inputs.lua")
local LAST = tonumber(os.getenv("GLOG_END") or "66700")
local cpu = manager.machine.devices[":maincpu"]
local mem = cpu.spaces["program"]
local iosp = cpu.spaces["io"]
local scr = manager.machine.screens[":screen"]
local LT = scr.frame_period / 256
local function line() local p = 256 - scr:time_until_pos(0, 0) / LT; return math.floor(p + 0.5) % 256 end
local ev = assert(io.open(os.getenv("GLOG_EV") or "ev.bin", "wb"))
local snap = assert(io.popen(os.getenv("GLOG_SNAP") or "cat > /dev/null", "w"))
local fr, n8 = 0, 0
local function put(k, p, d, m) ev:write(string.pack("<BBHHHI", k, p & 0xff, d & 0xffff, m & 0xffff, line(), fr)) end
local st = cpu.state
_G.g_ior = iosp:install_read_tap(0x00, 0xff, "glr", function(o, d, m) put(0, o, d, m) end)
_G.g_iow = iosp:install_write_tap(0x00, 0xff, "glw", function(o, d, m) put(1, o, d, m) end)
_G.g_vec = mem:install_read_tap(0x20, 0x2f, "glv", function(o, d, m)
  if (o & 3) ~= 0 then return end
  local v = o >> 2
  local ps = st["PS"].value
  local ip = (st["PC"].value - ps * 16) & 0xffff
  put(2, v, ip, ps)
  do
    n8 = n8 + 1
    local r = string.pack("<c4I4I4", "SNAP", n8, fr)
    for _, k in ipairs({"AW", "CW", "DW", "BW", "SP", "BP", "IX", "IY", "DS1", "PS", "SS", "DS0"}) do r = r .. string.pack("<I2", st[k].value) end
    r = r .. string.pack("<I2", ip)
    snap:write(r, mem:read_range(0xE0000, 0xEFFFF, 8), mem:read_range(0xD0000, 0xDFFFF, 8), mem:read_range(0xF8000, 0xF8FFF, 8))
  end
end)
_G.g_fr = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  put(4, 0, 0, 0)
  if fr >= LAST then ev:close(); snap:close(); manager.machine:exit() end
end)
