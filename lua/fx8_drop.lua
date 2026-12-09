-- fx8_drop.lua: does a special orb fire when DROPPED (anchor popped)?
--
-- Green pair at (2,4)/(2,5) with the orb hanging at (3,4). The straight
-- first shot (always green from this savestate) contacts (2,4) and
-- snaps to (3,3) beside the pair, popping all three greens; the orb
-- loses its anchors and falls. If falling triggers the effect, the
-- after-grid and screenshots show it (rows 0-1 give it a target).
--
-- Env: PB_CODE (default 9), PB_TAG.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local CODE = tonumber(os.getenv("PB_CODE")) or 9
local TAG = os.getenv("PB_TAG") or ("c" .. CODE)

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local logf = assert(io.open(lib.OUT .. "fx8_" .. TAG .. ".log", "w"))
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
memory.write_u8(cell(2, 4), 4, "WRAM")
memory.write_u8(cell(2, 5), 4, "WRAM")
memory.write_u8(cell(3, 4), CODE, "WRAM")
memory.write_u16_le(COUNT, 18, "WRAM")
memory.write_u8(COMPRESS, 9, "WRAM")

dump_grid("fx8_" .. TAG .. "_before.bin")
log(string.format("count before %d", memory.read_u16_le(COUNT, "WRAM")))
lib.press("B", 4)
for i = 1, 5 do
	lib.wait(20)
	client.screenshot(string.format("%sfx8_%s_t%d.png", lib.OUT, TAG, i))
end
lib.wait(300)
dump_grid("fx8_" .. TAG .. "_after.bin")
client.screenshot(lib.OUT .. "fx8_" .. TAG .. "_after.png")
log(string.format("count after %d", memory.read_u16_le(COUNT, "WRAM")))
logf:close()
client.exit()
