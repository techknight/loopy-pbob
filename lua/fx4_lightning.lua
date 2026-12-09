-- fx4_lightning.lua: which way does the bolt sweep?
--
-- fx3 (orb at (2,3), row 2 full) removed cols 0-3 and kept 4-7 --
-- leftward to the wall. Here row 2 is filled ONLY to the orb's right
-- (cols 4-7, left side empty). If the bolt can also sweep right, this
-- removes them; if it is strictly leftward, only the orb vanishes.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local logf = assert(io.open(lib.OUT .. "fx4.log", "w"))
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
memory.write_u8(cell(2, 3), 10, "WRAM")
local right = { 3, 4, 7, 1 }
for i, v in ipairs(right) do
	memory.write_u8(cell(2, 3 + i), v, "WRAM")
end
memory.write_u16_le(COUNT, 20, "WRAM")
memory.write_u8(COMPRESS, 9, "WRAM")

dump_grid("fx4_before.bin")
log(string.format("count before %d", memory.read_u16_le(COUNT, "WRAM")))
lib.press("B", 4)
for i = 1, 4 do
	lib.wait(20)
	client.screenshot(string.format("%sfx4_t%d.png", lib.OUT, i))
end
lib.wait(300)
dump_grid("fx4_after.bin")
client.screenshot(lib.OUT .. "fx4_after.png")
log(string.format("count after %d", memory.read_u16_le(COUNT, "WRAM")))
logf:close()
client.exit()
