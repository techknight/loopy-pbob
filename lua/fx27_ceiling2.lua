-- fx27_ceiling2.lua: does the ceiling strip stack downward as the ceiling
-- descends, or stay a fixed two rows at the top of the field?
--
-- fx26 answered "where does the first strip land" but its forced drops
-- buried the field and it hit CONTINUE on the second one. This one keeps
-- the field shallow -- the grid rows below 6 are zeroed before each shot --
-- so several drops in a row are survivable, and shoots the screen plus the
-- canvas map shadow after each.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200 -- $7FD200, 16 rows of 0x10

local f = assert(io.open(lib.OUT .. "ceiling2.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "walk_us.State")
lib.wait(120)
client.screenshot(lib.OUT .. "ceil2_00.png")
lib.dump("WRAM", lib.OUT .. "ceil2_00_map.bin", 0x1B000, 0x600)
lib.dump("WRAM", lib.OUT .. "ceil2_00_grid.bin", GRID, 0x100)

for d = 1, 5 do
	-- Keep the field shallow: empty everything from row 6 down.
	for r = 6, 15 do
		for c = 0, 7 do
			memory.write_u16_le(GRID + r * 0x10 + c * 2, 0, "WRAM")
		end
	end
	memory.write_u16_le(0x08D2, 1, "WRAM")
	lib.press("B", 4)
	lib.wait(240)
	client.screenshot(string.format("%sceil2_%02d.png", lib.OUT, d))
	lib.dump("WRAM", string.format("%sceil2_%02d_map.bin", lib.OUT, d),
		0x1B000, 0x600)
	lib.dump("WRAM", string.format("%sceil2_%02d_grid.bin", lib.OUT, d),
		GRID, 0x100)
	say(string.format("after drop %d: $08D2=%d $08DE=%d $BE=%d "
		.. "map[4,10]=%04X map[6,10]=%04X map[8,10]=%04X", d,
		memory.read_u16_le(0x08D2, "WRAM"),
		memory.read_u16_le(0x08DE, "WRAM"),
		memory.read_u8(0xBE, "WRAM"),
		memory.read_u16_le(0x1B114, "WRAM"),
		memory.read_u16_le(0x1B194, "WRAM"),
		memory.read_u16_le(0x1B214, "WRAM")))
end
f:close()
client.exit()
