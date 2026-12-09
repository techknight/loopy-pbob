-- poke_specials.lua: identify the special bubble sprites by construction.
--
-- Poking a colour code into the live grid does not draw it (the game only
-- repaints cells its own logic touches), but the ceiling compress repaints
-- the whole field. So: poke candidate codes into empty row 4 at spaced
-- columns, set the shots-until-compress counter to 1, fire once -- the
-- compress redraw materialises each code's sprite at an exactly known
-- cell. Codes 9, 10, 11 are the observed specials; 12 and 13 are probed
-- for completeness.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)

-- Row 4 (storage): byte GRID + 4*0x20 + c*2. Codes at columns 0,2,4,6;
-- code 13 at row 6 column 3 for elbow room.
local pokes = {
	-- anchored: row 4 cells neighbour the fully occupied row 3
	{ 4, 1, 9 }, { 4, 3, 10 }, { 4, 5, 11 }, { 4, 7, 12 },
}
for _, p in ipairs(pokes) do
	local r, c, code = p[1], p[2], p[3]
	memory.write_u8(GRID + (r // 2) * 0x20 + (r % 2) * 0x10 + c * 2,
	                code, "WRAM")
end
memory.write_u8(0x08D2, 1, "WRAM")

lib.wait(40, { Left = true }) -- aim into the red column: green shot, no pop
lib.press("B", 4)
lib.wait(400) -- shot resolves, compress fires, redraw settles

client.screenshot(lib.OUT .. "poked_specials.png")
local g = assert(io.open(lib.OUT .. "poked_grid.bin", "wb"))
g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
g:close()
console.log("poke_specials: done")
client.exit()

