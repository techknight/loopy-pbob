-- fx9_score.lua: scoring-formula measurements.
--
-- Cases (fresh savestate each; the first shot is always green):
--   pop3..pop8   green run on row 0, shot joins -> pop of n
--   drop1..drop6 green pair at (0,3)/(0,4) anchoring a hanging chain of
--                k non-greens; pop the pair -> k simultaneous drops
--   detach       as drop2 but the chain ends in a FLAME orb far from the
--                shot's landing cell: discriminates "detach fires the
--                orb" vs "only shot contact/adjacency fires it"
--
-- Output: fx9_<case>.png (score read offline) + grid dump.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local function cell(r, c)
	return GRID + (r // 2) * 0x20 + (r % 2) * 0x10 + c * 2
end

local function dump_grid(name)
	local g = assert(io.open(lib.OUT .. name, "wb"))
	g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
	g:close()
end

-- chain cells for the drop cases, in hang order (each anchored to the
-- previous; head anchors to (0,4))
local chain = {
	{ 1, 4, 5 }, { 2, 5, 1 }, { 3, 5, 6 }, { 4, 6, 7 }, { 5, 6, 2 },
	{ 6, 7, 5 },
}

local cases = {}
local only = os.getenv("PB_CASES")
for n = 3, 8 do
	cases[#cases + 1] = { name = "pop" .. n, greens = n - 1, hang = 0 }
end
for k = 1, 6 do
	cases[#cases + 1] = { name = "drop" .. k, greens = 2, hang = k }
end
cases[#cases + 1] = { name = "detach", greens = 2, hang = 1, orb = true }
if only then
	local keep = {}
	for _, cs in ipairs(cases) do
		if only:find(cs.name, 1, true) then keep[#keep + 1] = cs end
	end
	cases = keep
end

for _, cs in ipairs(cases) do
	savestate.load(lib.OUT .. "level1.State")
	lib.wait(130)
	for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
	local placed = 0
	if cs.greens == 2 then
		memory.write_u8(cell(0, 3), 4, "WRAM")
		memory.write_u8(cell(0, 4), 4, "WRAM")
		placed = 2
	else
		-- contiguous run through cols 3/4 so the shot always connects
		local c0 = 5 - cs.greens
		local c1 = 4
		if c0 < 0 then
			c1 = c1 - c0
			c0 = 0
		end
		for c = c0, c1 do
			memory.write_u8(cell(0, c), 4, "WRAM")
			placed = placed + 1
		end
	end
	for i = 1, cs.hang do
		local h = chain[i]
		memory.write_u8(cell(h[1], h[2]), h[3], "WRAM")
		placed = placed + 1
	end
	if cs.orb then
		memory.write_u8(cell(2, 5), 9, "WRAM")
		placed = placed + 1
	end
	memory.write_u16_le(COUNT, placed, "WRAM")
	memory.write_u8(COMPRESS, 9, "WRAM")
	lib.press("B", 4)
	lib.wait(420)
	dump_grid("fx9_" .. cs.name .. "_grid.bin")
	client.screenshot(lib.OUT .. "fx9_" .. cs.name .. ".png")
	console.log("fx9 " .. cs.name .. " done")
end
client.exit()
