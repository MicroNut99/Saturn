-- frz.lua: each frame of MAME's run - the game's state, its area, a sum of the sprite RAM: where the board's own picture stands still
local cpu = manager.machine.devices[":maincpu"]; local mem = cpu.spaces["program"]
local out = io.open(os.getenv("FRZ_OUT") or "frz.txt", "w"); local last = tonumber(os.getenv("FRZ_END") or "14000"); local n = 0
emu.register_frame_done(function()
  n = n + 1
  local s = 0
  for a = 0xf8000, 0xf87fe, 8 do s = (s * 31 + mem:read_u32(a) + mem:read_u32(a + 4)) & 0xffffffff end
  out:write(string.format("%d %d %d %08x\n", n, mem:read_u8(0xe229d), mem:read_u8(0xe21d7), s))
  if n >= last then out:close(); manager.machine:exit() end
end)
