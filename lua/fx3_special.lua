-- fx3_special.lua: map a special orb's zone of effect.
--
-- fx2 showed contact with the fired shot triggers an orb, and flame
-- burns UPWARD -- so a target layout must surround the orb on every
-- side. Orb at (2,3) directly above the straight shot's contact point;
-- material above (rows 0-1 full), beside (row 2 filled with distinct
-- colours), and below on both flanks (rows 3-4, keeping the centre
-- channel at cols 3/4 clear for the shot). All colours distinct enough
-- that the random shot colour can never form a group of 3.
--
-- Env: PB_CODE (default 9), PB_TAG.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local CODE = tonumber(os.getenv("PB_CODE")) or 9
local TAG = os.getenv("PB_TAG") or ("c" .. CODE)

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local logf = assert(io.open(lib.OUT .. "fx3_" .. TAG .. ".log", "w"))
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
local layout = {
	[0] = { 8, 8, 8, 8, 8, 8, 8, 8 },
	[1] = { 5, 5, 5, 5, 5, 5, 5 },
	[2] = { 1, 2, 6, CODE, 3, 4, 7, 1 },
	[3] = { 0, 7, 3, 0, 0, 2, 6 },
	[4] = { 0, 4, 1, 0, 0, 0, 3, 5 },
}
local n = 0
for r = 0, 4 do
	for c, v in ipairs(layout[r]) do
		if v ~= 0 then
			memory.write_u8(cell(r, c - 1), v, "WRAM")
			n = n + 1
		end
	end
end
memory.write_u16_le(COUNT, n, "WRAM")
memory.write_u8(COMPRESS, 9, "WRAM")

dump_grid("fx3_" .. TAG .. "_before.bin")
log(string.format("count before %d (placed %d)",
                  memory.read_u16_le(COUNT, "WRAM"), n))
lib.press("B", 4)
for i = 1, 6 do
	lib.wait(20)
	client.screenshot(string.format("%sfx3_%s_t%d.png", lib.OUT, TAG, i))
end
lib.wait(300)
dump_grid("fx3_" .. TAG .. "_after.bin")
client.screenshot(lib.OUT .. "fx3_" .. TAG .. "_after.png")
log(string.format("count after %d", memory.read_u16_le(COUNT, "WRAM")))
log("fx3 done, code " .. CODE)
logf:close()
client.exit()
