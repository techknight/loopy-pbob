-- fx_special.lua: trigger a special orb under controlled conditions.
--
-- Layout poked into a zeroed grid: row 0 all silver, row 1 all purple,
-- the special (PB_CODE) at row 2 col 3. A far-right throwaway shot with
-- shots-until-compress=1 forces the whole-field repaint (the only thing
-- that draws poked cells), shifting the layout down one row. Then the
-- aimer is re-centred with shoulder L and a straight shot is fired into
-- the orb. Grid dumps before/after plus a screenshot burst through the
-- resolution show what the orb actually does (burn area / clear row /
-- wash column / nothing).
--
-- Env: PB_CODE = live code to test (9/10/11/12), PB_TAG = output tag.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local CODE = tonumber(os.getenv("PB_CODE")) or 9
local TAG = os.getenv("PB_TAG") or ("c" .. CODE)

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2
local AIM = 0x00BC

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

-- Zeroed field, then the probe layout.
for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
for c = 0, 7 do memory.write_u8(cell(0, c), 8, "WRAM") end -- silver
for c = 0, 6 do memory.write_u8(cell(1, c), 5, "WRAM") end -- purple
memory.write_u8(cell(2, 3), CODE, "WRAM")
memory.write_u16_le(COUNT, 16, "WRAM")

-- Repaint pass: compress after one throwaway shot aimed far right.
memory.write_u8(COMPRESS, 1, "WRAM")
lib.wait(45, { Right = true })
lib.press("B", 4)
lib.wait(400)
dump_grid("fx_" .. TAG .. "_setup.bin")
client.screenshot(lib.OUT .. "fx_" .. TAG .. "_setup.png")

-- Test shot: re-centre (shoulder L snaps the aim home), fire straight up
-- into the orb (now at row 3 col 3 after the shift).
memory.write_u8(COMPRESS, 9, "WRAM")
lib.press("L", 4)
lib.wait(90)
console.log(string.format("aim after L: %04X", memory.read_u16_le(AIM, "WRAM")))
console.log(string.format("count before: %d", memory.read_u16_le(COUNT, "WRAM")))
lib.press("B", 4)
for i = 1, 6 do
	lib.wait(20)
	client.screenshot(string.format("%sfx_%s_t%02d.png", lib.OUT, TAG, i))
end
lib.wait(300)
dump_grid("fx_" .. TAG .. "_after.bin")
client.screenshot(lib.OUT .. "fx_" .. TAG .. "_after.png")
console.log(string.format("count after: %d", memory.read_u16_le(COUNT, "WRAM")))
console.log("fx_special done: code " .. CODE)
client.exit()
