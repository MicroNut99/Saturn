-- R-Type Leo Saturn step 2: a window of the main CPU for the PC checker (tools/v33/lock)
-- at frame N0 (CAP_FROM): the V33's registers and the memory the CPU sees (RAM, VRAM, sprite RAM, palette) -> state.bin;
-- then CAP_FRAMES frames of the debugger's trace with the registers after each instruction (trace.txt), every I/O port
-- read and write in order (io.txt) and the memory at each frame's end (mem_<n>.bin). The play is play_inputs.lua's.
dofile(os.getenv("PLAY") or "play_inputs.lua")   -- (its pokes stop in each window: cap_nopoke below)
-- CAP_LIST="f1,f2,...": several windows in one run, each in CAP_DIR/<f>/ (CAP_FROM: one window, in CAP_DIR itself)
local NF = tonumber(os.getenv("CAP_FRAMES") or "10")
local ROOT = os.getenv("CAP_DIR") or "cap"
local WIN = {}
if os.getenv("CAP_LIST") then for f in string.gmatch(os.getenv("CAP_LIST"), "%d+") do WIN[#WIN + 1] = { tonumber(f), ROOT .. "/" .. f } end
else WIN[1] = { tonumber(os.getenv("CAP_FROM") or "3700"), ROOT } end
local wi = 1
local N0, DIR = WIN[1][1], WIN[1][2]
_G.cap_nopoke = function(fr) for _, w in ipairs(WIN) do if fr >= w[1] - 1 and fr <= w[1] + NF then return true end end return false end
local cpu = manager.machine.devices[":maincpu"]
local mem = cpu.spaces["program"]
local iosp = cpu.spaces["io"]
local iolog = nil
local function dump(name)
  local f = io.open(DIR .. "/" .. name, "wb")
  local t = {}
  for a = 0xD0000, 0xEFFFF, 2 do t[#t + 1] = string.pack("<I2", mem:read_u16(a)) end   -- VRAM + RAM
  for a = 0xF8000, 0xF8FFF, 2 do t[#t + 1] = string.pack("<I2", mem:read_u16(a)) end   -- sprite RAM + palette
  f:write(table.concat(t)); f:close()
end
_G.tr = iosp:install_read_tap(0x00, 0xFF, "ior", function(o, d, m)
  if iolog then iolog:write(string.format("R %02x %04x %04x\n", o, m & 0xffff, d & 0xffff)) end return d end)
_G.tw = iosp:install_write_tap(0x00, 0xFF, "iow", function(o, d, m)
  if iolog then iolog:write(string.format("W %02x %04x %04x\n", o, m & 0xffff, d & 0xffff)) end end)
local fr = 0
_G.f_cap = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  local d = manager.machine.debugger
  if fr == 2 then d:command("go") end
  if fr == N0 then
    local s = cpu.state
    local f = io.open(DIR .. "/regs.txt", "w")
    for _, r in ipairs({"AW","BW","CW","DW","SP","BP","IX","IY","DS0","DS1","SS","PS","PC","PSW"}) do f:write(string.format("%s %x\n", r, s[r].value)) end
    f:close()
    dump("state.bin")
    iolog = io.open(DIR .. "/io.txt", "w")
    d:command('trace ' .. DIR .. '/trace.txt,maincpu,noloop,{tracelog "%04X %04X %04X %04X %04X %04X %04X %04X %04X %04X %04X %04X %04X ",aw,bw,cw,dw,sp,bp,ix,iy,ds0,ds1,ss,ps,psw}')
  elseif fr > N0 and fr <= N0 + NF then
    iolog:write(string.format("F %d\n", fr - N0)); iolog:flush()
    dump(string.format("mem_%d.bin", fr - N0))
    if fr == N0 + NF then
      d:command("trace off"); iolog:close(); iolog = nil
      wi = wi + 1
      if wi > #WIN then manager.machine:exit() else N0, DIR = WIN[wi][1], WIN[wi][2] end
    end
  end
end)
