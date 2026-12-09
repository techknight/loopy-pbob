-- fx30_diff.lua: read the difficulty code $0B3E and the continue count
-- $09F8 out of the existing savestates, to pin what the game-completion
-- bonus (sub_0C8000) pays at the settings the port ships with.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "diff.log", "w"))
for _, st in ipairs({ "level1", "walk_us", "inplay_us", "round99",
                      "cardwalk", "post99" }) do
	savestate.load(lib.OUT .. st .. ".State")
	lib.wait(2)
	f:write(string.format("%-10s $0B3E=%d $09F8=%d $0538=%d $0B40=%d "
		.. "$0B42=%d\n", st,
		memory.read_u16_le(0x0B3E, "WRAM"),
		memory.read_u16_le(0x09F8, "WRAM"),
		memory.read_u16_le(0x0538, "WRAM"),
		memory.read_u16_le(0x0B40, "WRAM"),
		memory.read_u16_le(0x0B42, "WRAM")))
end
f:close()
client.exit()
