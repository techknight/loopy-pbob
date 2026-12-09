-- fx29_ceil_r1.lua: the same forced ceiling drops as fx27, but on round 1,
-- to check a second theme's strip art against the port.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200

savestate.load(lib.OUT .. "level1.State")
lib.wait(180)
client.screenshot(lib.OUT .. "ceilr1_00.png")

for d = 1, 2 do
	for r = 6, 15 do
		for c = 0, 7 do
			memory.write_u16_le(GRID + r * 0x10 + c * 2, 0, "WRAM")
		end
	end
	memory.write_u16_le(0x08D2, 1, "WRAM")
	lib.press("B", 4)
	lib.wait(240)
	client.screenshot(string.format("%sceilr1_%02d.png", lib.OUT, d))
end
lib.dump("WRAM", lib.OUT .. "ceilr1_map.bin", 0x1B000, 0x600)
client.exit()
