-- R-Type Leo Saturn (docs/17): which tiles and sprites the whole game draws - step 1's run (play_inputs.lua, frames 1 to
-- GFX_END), every GFX_EVERY frames: the tile maps of the VRAM bases the three playfields show (all 64 x 64 entries)
-- and the sprite RAM's list. Writes GFX_OUT: "t <code> <first frame> <last frame>" / "s ..." for each code seen.
dofile(os.getenv("PLAY") or "play_inputs.lua")
local EVERY = tonumber(os.getenv("GFX_EVERY") or "8")
local LAST = tonumber(os.getenv("GFX_END") or "66700")
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local iosp = manager.machine.devices[":maincpu"].spaces["io"]
local master = {0, 0, 0}
_G.tm = iosp:install_write_tap(0x98, 0x9D, "mc", function(o, d, m) local i = (o - 0x98) >> 1; if i < 3 then master[i + 1] = d end end)
local tf, tl, sf, sl = {}, {}, {}, {}
local fr = 0
local function seen(f, l, c) if not f[c] then f[c] = fr end; l[c] = fr end
_G.fg = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  if fr % EVERY == 0 then
    local bases = {}
    for L = 1, 3 do if (master[L] & 0x10) == 0 then bases[(master[L] & 3)] = true end end
    for b, _ in pairs(bases) do
      local a0 = 0xD0000 + b * 0x4000
      for i = 0, 4095 do
        local attr = mem:read_u16(a0 + 4 * i + 2)
        local code = (mem:read_u16(a0 + 4 * i) + ((attr & 0x8000) << 1)) & 0xffff
        seen(tf, tl, code)
      end
    end
  end
  if fr % 2 == 0 then
    local o = 0
    while o < 0x400 do
      local w0 = mem:read_u16(0xF8000 + 2 * o)
      local code = mem:read_u16(0xF8000 + 2 * o + 2)
      local ncol = 1 << ((w0 >> 11) & 3); local nrow = 1 << ((w0 >> 9) & 3)
      if (mem:read_u16(0xF8000 + 2 * o + 6) & 0x1ff) ~= 0 or w0 ~= 0 then
        for c = 0, ncol - 1 do for r = 0, nrow - 1 do seen(sf, sl, (code + 8 * c + r) & 0x7fff) end end
      end
      o = o + 4 * ncol
    end
  end
  if fr >= LAST then
    local f = io.open(os.getenv("GFX_OUT") or "gfxuse.txt", "w")
    for c, a in pairs(tf) do f:write(string.format("t %d %d %d\n", c, a, tl[c])) end
    for c, a in pairs(sf) do f:write(string.format("s %d %d %d\n", c, a, sl[c])) end
    f:close(); manager.machine:exit()
  end
end)
