-- the main CPU's instructions in chosen frames (the debugger's trace), with the same play as measure.lua
dofile("play_inputs.lua")
local W = {}   -- frame -> name
for _, s in ipairs({ {3704,"a0t"},{6029,"a0b"},{15957,"a1t"},{16264,"a1b"},{24315,"a2t"},{29552,"a2b"},{33362,"a3t"},{37400,"a3b"},{43135,"a4t"},{49592,"a4b"},{53648,"a5t"},{61680,"a5b"} }) do W[s[1]] = s[2] end
local fr, on = 0, nil
_G.f2 = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  local d = manager.machine.debugger
  if fr == 2 then
    d:command('bpset 30794,1,{printf "S %d %d",totalcycles,frame; g}')
    d:command('bpset 30787,1,{printf "E %d %d",totalcycles,frame; g}')
    d:command("go")
  end
  if on and fr == on + 3 then d:command("trace off"); on = nil end
  if W[fr] then d:command("trace tr/" .. W[fr] .. ".txt,maincpu"); on = fr end
  if fr == 61700 then manager.machine:exit() end
end)
