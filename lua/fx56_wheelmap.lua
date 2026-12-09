-- fx56_wheelmap.lua: the base wheel AS THE ORIGINAL WRITES IT.
--
-- sub_00CF56 stages 14 BG1 map cells into $7F:B800 and sub_00862F DMAs
-- the six-row shadow to VRAM word $5EE0 = BG1 map row 23. This logs the
-- map itself -- rows 24..30, cols 8..23 -- one frame at a time while the
-- crank turns, so the port's pb_gr_strip/pb_gr_pos can be checked cell
-- for cell against it instead of against a screenshot.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local ROW23 = 0x5EE0 * 2   -- byte address of BG1 map row 23

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function vw(row, col)
	return memory.read_u16_le(ROW23 + (row - 23) * 64 + col * 2, "VRAM")
end

local f = assert(io.open(lib.OUT .. "wheelmap.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "level1.State")
lib.wait(30)

local function snap(tag)
	say(string.format("[%s] wheel=%d aim=%04X", tag, rd(0x08B6), rd(0x08BA)))
	for row = 24, 30 do
		local t = {}
		for col = 8, 23 do
			t[#t + 1] = string.format("%04X", vw(row, col))
		end
		say(string.format("  r%02d %s", row, table.concat(t, " ")))
	end
end

snap("idle")
for i = 1, 50 do
	lib.wait(1, { Left = true })
	snap("L" .. i)
end
for i = 1, 20 do
	lib.wait(1, { Right = true })
	snap("R" .. i)
end
f:close()
console.log("fx56: done")
client.exit()
