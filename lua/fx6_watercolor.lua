-- fx6_watercolor.lua: what colour does the water wash paint?
--
-- The level-1 savestate always deals green then red, and every wash so
-- far painted red -- shot colour, next-ball colour and a fixed red are
-- confounded. Advance the queue one step first (throwaway straight shot
-- into a bait pair, then rebuild the grid), so the orb is hit by the RED
-- shot with a fresh next colour on deck. The wash colour then separates
-- the hypotheses (screenshots capture the launcher for ground truth).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local logf = assert(io.open(lib.OUT .. "fx6.log", "w"))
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

-- Throwaway shot to advance the colour queue.
for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
memory.write_u8(cell(0, 3), 8, "WRAM")
memory.write_u8(cell(0, 4), 8, "WRAM")
memory.write_u16_le(COUNT, 2, "WRAM")
memory.write_u8(COMPRESS, 9, "WRAM")
lib.press("B", 4)
lib.wait(250)

-- Rebuild: water orb in the straight path, ladder in the wash column.
for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
for c = 0, 7 do memory.write_u8(cell(0, c), 8, "WRAM") end
for c = 0, 6 do memory.write_u8(cell(1, c), 5, "WRAM") end
memory.write_u8(cell(2, 2), 6, "WRAM")
memory.write_u8(cell(2, 3), 11, "WRAM")
memory.write_u8(cell(3, 2), 3, "WRAM")
memory.write_u8(cell(5, 2), 7, "WRAM")
memory.write_u16_le(COUNT, 19, "WRAM")
memory.write_u8(COMPRESS, 9, "WRAM")
client.screenshot(lib.OUT .. "fx6_prefire.png") -- launcher: current + next
dump_grid("fx6_before.bin")
log(string.format("count before %d", memory.read_u16_le(COUNT, "WRAM")))
lib.press("B", 4)
for i = 1, 4 do
	lib.wait(25)
	client.screenshot(string.format("%sfx6_t%d.png", lib.OUT, i))
end
lib.wait(300)
dump_grid("fx6_after.bin")
client.screenshot(lib.OUT .. "fx6_after.png")
log(string.format("count after %d", memory.read_u16_le(COUNT, "WRAM")))
logf:close()
client.exit()
