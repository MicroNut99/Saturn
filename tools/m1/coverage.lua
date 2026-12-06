-- coverage.lua: which instructions the whole game runs - the debugger's trace (PS and the instruction, loops left
-- out) for COV_ON frames of every COV_EVERY (and every frame up to COV_ALL), with step 1's play, into the file COV_OUT
-- (a fifo read by tools/v33/covpcs.py). R-Type Leo Saturn, docs/05.
dofile(os.getenv("PLAY") or "play_inputs.lua")
local OUT = os.getenv("COV_OUT") or "cov.fifo"
local EVERY = tonumber(os.getenv("COV_EVERY") or "10")
local ON = tonumber(os.getenv("COV_ON") or "2")
local ALL = tonumber(os.getenv("COV_ALL") or "720")
local LAST = tonumber(os.getenv("COV_LAST") or "66700")
-- (COV_WIN="a-b,c-d": those frames traced whole as well - docs/37: the scenes the play's sampling passes over, and
-- every jump through a table in them, which no run on the PC host's fallback can add)
local WIN = {}
for a, b in string.gmatch(os.getenv("COV_WIN") or "", "(%d+)-(%d+)") do WIN[#WIN + 1] = { tonumber(a), tonumber(b) } end
local function inwin(f) for _, w in ipairs(WIN) do if f >= w[1] and f <= w[2] then return true end end return false end
local fr, on = 0, false
_G.f_cov = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  local d = manager.machine.debugger
  if fr == 2 then d:command("go") end
  local want = fr <= ALL or (fr % EVERY) < ON or inwin(fr)
  if want and not on then d:command('trace ' .. OUT .. ',maincpu,noloop,{tracelog "%04X ",ps}'); on = true
  elseif on and not want then d:command("trace off"); on = false end
  if fr == LAST then if on then d:command("trace off") end; manager.machine:exit() end
end)
