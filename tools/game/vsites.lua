-- which V33 instructions write VRAM (D0000-DFFFF): docs/27. VS_END frames; VS_OUT "<cs:ip> <count>"
dofile(os.getenv("PLAY") or "play_inputs.lua")
local LAST = tonumber(os.getenv("VS_END") or "66700")
local cpu = manager.machine.devices[":maincpu"]
local mem = cpu.spaces["program"]
local st = cpu.state
local n = {}
_G.tv = mem:install_write_tap(0xD0000, 0xDFFFF, "vs", function(o, d, m)
  local k = string.format("%05x", st["CURPC"].value)   -- (the writing instruction's linear address)
  n[k] = (n[k] or 0) + 1
end)
local fr = 0
_G.fv = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  if fr >= LAST then
    local f = io.open(os.getenv("VS_OUT") or "vsites.txt", "w")
    for k, v in pairs(n) do f:write(k .. " " .. v .. "\n") end
    f:close(); manager.machine:exit()
  end
end)
