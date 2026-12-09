-- fx13_walls.lua: wall positions + multi-bounce flight over an empty
-- field. Grid zeroed (count kept nonzero so the round keeps running);
-- steep shots ping-pong between the walls until the ceiling. Logs the
-- shot slot ($085A/$085E) every frame.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local csv = assert(io.open(lib.OUT .. "fx13_flight.csv", "w"))
csv:write("case,frame,x,y\n")

for _, dir in ipairs({ "Right", "Left" }) do
	savestate.load(lib.OUT .. "level1.State")
	lib.wait(130)
	for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
	memory.write_u16_le(0x08A2, 99, "WRAM")
	memory.write_u8(0x08D2, 9, "WRAM")
	lib.wait(60, { [dir] = true })
	lib.wait(12)
	lib.press("B", 4)
	for f = 1, 220 do
		emu.frameadvance()
		csv:write(string.format("%s,%d,%d,%d\n", dir, f,
			memory.read_u16_le(0x85A, "WRAM"),
			memory.read_u16_le(0x85E, "WRAM")))
	end
end
csv:close()
console.log("fx13 done")
client.exit()
