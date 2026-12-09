-- fx7_flame.lua: how tall is the burn cone?
--
-- Five full rows above a flame orb at (5,3); the straight shot reaches
-- it up the empty centre... no -- (5,3) is directly hittable because
-- rows 0-4 are full and the shot contacts the orb from below first.
-- Colour pattern is match-proof against the green first shot.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local logf = assert(io.open(lib.OUT .. "fx7.log", "w"))
local function log(s)
	logf:write(s .. "\n")
	logf:flush()
	console.log(s)
end

local function cell(r, c)
	return GRID + (r // 2) * 0x20 + (r % 2) * 0x10 + c * 2
end

local function dump_grid(name)
	local g = assert(io.open(lib.OUT .. name, "wb"))
	g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
	g:close()
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)

for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
local rowpat = {
	[0] = { 8, 8, 8, 8, 8, 8, 8, 8 },
	[1] = { 5, 5, 5, 5, 5, 5, 5 },
	[2] = { 1, 2, 1, 2, 1, 2, 1, 2 },
	[3] = { 3, 6, 3, 6, 3, 6, 3 },
	[4] = { 1, 2, 1, 2, 1, 2, 1, 2 },
}
local n = 0
for r = 0, 4 do
	for c, v in ipairs(rowpat[r]) do
		memory.write_u8(cell(r, c - 1), v, "WRAM")
		n = n + 1
	end
end
memory.write_u8(cell(5, 3), 9, "WRAM")
n = n + 1
memory.write_u16_le(COUNT, n, "WRAM")
memory.write_u8(COMPRESS, 9, "WRAM")

dump_grid("fx7_before.bin")
log(string.format("count before %d (placed %d)",
                  memory.read_u16_le(COUNT, "WRAM"), n))
lib.press("B", 4)
for i = 1, 4 do
	lib.wait(25)
	client.screenshot(string.format("%sfx7_t%d.png", lib.OUT, i))
end
lib.wait(300)
dump_grid("fx7_after.bin")
client.screenshot(lib.OUT .. "fx7_after.png")
log(string.format("count after %d", memory.read_u16_le(COUNT, "WRAM")))
logf:close()
client.exit()
