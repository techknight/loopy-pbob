-- fx26_ceiling.lua: watch the ceiling drop, to settle where sub_00D0CB's
-- strip art actually lands on screen.
--
-- Fires repeatedly from walk_us.State so the compress counter $08D2 runs
-- down, and shoots a frame either side of every drop plus the canvas map
-- shadow ($7F:B000, 24 rows of 0x40) so the ring can be read directly.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "ceiling.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "walk_us.State")
lib.wait(120)

say(string.format("start $08D2=%d", memory.read_u16_le(0x08D2, "WRAM")))
-- Force a drop per shot: $08D2 is the shots-until-compress counter.
for d = 1, 4 do
	memory.write_u16_le(0x08D2, 1, "WRAM")
	lib.press("B", 4)
	lib.wait(200)
	client.screenshot(string.format("%sceil_%02d.png", lib.OUT, d))
	lib.dump("WRAM", string.format("%sceil_%02d_map.bin", lib.OUT, d),
		0x1B000, 0x600)
	lib.dump("WRAM", string.format("%sceil_%02d_grid.bin", lib.OUT, d),
		0x1D200, 0x100)
	say(string.format("after drop %d: $08D2=%d map[0,10]=%04X "
		.. "map[4,10]=%04X", d,
		memory.read_u16_le(0x08D2, "WRAM"),
		memory.read_u16_le(0x1B014, "WRAM"),
		memory.read_u16_le(0x1B114, "WRAM")))
end
f:close()
client.exit()
