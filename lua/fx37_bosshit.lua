-- fx37_bosshit.lua: how a boss hit is actually earned.
--
-- 80:A144 sticks the shot into the grid like any other, then sub_00A24E
-- resolves it; if that comes back with a code in $0896,Y of 9..11 the
-- special orbs fire, and code 0x0C -- the cage bubbles -- jumps to
-- 80:A1B0, which is the +100,000 / HP-- / shake path. So the fight looks
-- like "land next to the cage", not "thread a shot to the middle".
-- Fire a series of shots at a spread of aims and log HP, score and the
-- grid after each.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID, HP, AIM = 0x1D200, 0x0AAC, 0x08BA
local f = assert(io.open(lib.OUT .. "bosshit.log", "w"))

local function bcd()
	return string.format("%04X%04X", memory.read_u16_le(0x0958, "WRAM"),
		memory.read_u16_le(0x0954, "WRAM"))
end

local function grid()
	local out = {}
	for r = 0, 8 do
		local line = ""
		for c = 0, 7 do
			line = line .. string.format("%02X",
				memory.read_u16_le(GRID + r * 0x10 + c * 2, "WRAM"))
		end
		out[#out + 1] = line
	end
	return table.concat(out, " ")
end

savestate.load(lib.OUT .. "post99.State")
lib.wait(60)
f:write(string.format("start  hp=%d score=%s\n  %s\n",
	memory.read_u16_le(HP, "WRAM"), bcd(), grid()))

for shot = 1, 14 do
	-- Walk the aim across the field so the shots land in different
	-- places rather than stacking in one column.
	memory.write_u16_le(AIM, (shot * 9) % 0x60, "WRAM")
	lib.wait(4)
	lib.press("B", 4)
	lib.wait(200)
	f:write(string.format("shot %2d aim=%02X hp=%d score=%s\n  %s\n",
		shot, (shot * 9) % 0x60, memory.read_u16_le(HP, "WRAM"),
		bcd(), grid()))
	f:flush()
	client.screenshot(string.format("%shit_%02d.png", lib.OUT, shot))
end
f:close()
client.exit()
