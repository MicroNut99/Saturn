-- cmdlog.lua (docs/38): the sound commands the game sends (its writes of I/O port 0), each with its frame, to CMD_OUT.
-- PLAY: a play's script (tools/game/plays/); CMD_END: the last frame. The reference for the Saturn's own log
-- (snd.c gm_snd_log, tools/ymir/pgrun.py).
local io = manager.machine.devices[":maincpu"].spaces["io"]
local out = io.open and nil
local f = assert(_G.io.open(os.getenv("CMD_OUT") or "cmds.txt", "w"))
local fr, last = 0, tonumber(os.getenv("CMD_END") or "6000")
if os.getenv("PLAY") then dofile(os.getenv("PLAY")) end
_G.c_tap = io:install_write_tap(0, 1, "cmd", function(offset, data, mask)
  if offset == 0 and (mask & 0xff) ~= 0 then f:write(string.format("%d %02x\n", fr, data & 0xff)) end
end)
_G.c_fr = emu.add_machine_frame_notifier(function()
  fr = fr + 1
  if fr >= last then f:close(); manager.machine:exit() end
end)
