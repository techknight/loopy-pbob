-- fx5_water.lua: map the water wash.
--
-- fx3 suggested water RECOLOURS the orb's below-neighbours (the resting
-- shot at (3,3) and the yellow at (3,2) both came out red; count showed
-- nothing removed but the orb). Here: orb at (2,3), a ladder of distinct
-- colours down the left flank (col 2, rows 3-6) plus right-flank cells,
-- and grid dumps every 30 frames through the effect to watch the wash
-- progress cell by cell.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local TAG = os.getenv("PB_TAG") or "w1"

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local logf = assert(io.open(lib.OUT .. "fx5_" .. TAG .. ".log", "w"))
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
for c = 0, 7 do memory.write_u8(cell(0, c), 8, "WRAM") end
for c = 0, 6 do memory.write_u8(cell(1, c), 5, "WRAM") end
local place = {
	{ 2, 1, 1 }, { 2, 2, 6 }, { 2, 3, 11 }, { 2, 5, 4 }, { 2, 6, 7 },
	-- left-flank ladder beside the fall column
	{ 3, 2, 3 }, { 4, 2, 4 }, { 5, 2, 7 }, { 6, 2, 1 },
	-- right flank, clear of the column
	{ 3, 4, 2 }, { 4, 5, 6 },
}
for _, p in ipairs(place) do
	memory.write_u8(cell(p[1], p[2]), p[3], "WRAM")
end
memory.write_u16_le(COUNT, 15 + #place, "WRAM")
memory.write_u8(COMPRESS, 9, "WRAM")

dump_grid("fx5_" .. TAG .. "_d00.bin")
log(string.format("count before %d", memory.read_u16_le(COUNT, "WRAM")))
lib.press("B", 4)
for i = 1, 10 do
	lib.wait(30)
	dump_grid(string.format("fx5_%s_d%02d.bin", TAG, i))
	client.screenshot(string.format("%sfx5_%s_t%02d.png", lib.OUT, TAG, i))
end
lib.wait(200)
dump_grid("fx5_" .. TAG .. "_dff.bin")
client.screenshot(lib.OUT .. "fx5_" .. TAG .. "_after.png")
log(string.format("count after %d", memory.read_u16_le(COUNT, "WRAM")))
logf:close()
client.exit()
