-- fx33_bossvars.lua: watch the boss driver's variables through the fight.
--
-- sub_05EF79 is the whole boss tick, gated on $0AAA: it runs the fall
-- ($0AB8/$0AB6), the animation script ($0AA2 timer / $0AA4 pc / $0AA8
-- frame), the OAM build and the palette swap ($0AAC HP / $0AB4 hit).
-- Log them a frame at a time so the script's actual trace can be read
-- back against the table at $85:F3A7.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "bossvars.log", "w"))
local function u16(a) return memory.read_u16_le(a, "WRAM") end

savestate.load(lib.OUT .. "post99_obs.State")
lib.wait(60)

local prev = nil
for i = 1, 1200 do
	local row = string.format("$0AAA=%04X pc=%04X tim=%04X frame=%04X "
		.. "loop=%04X hp=%04X hit=%04X y=%04X vy=%04X f2=%04X g=%04X",
		u16(0x0AAA), u16(0x0AA4), u16(0x0AA2), u16(0x0AA8), u16(0x0AA6),
		u16(0x0AAC), u16(0x0AB4), u16(0x0AB6), u16(0x0AB8), u16(0x0AB2),
		u16(0x0ABA))
	if row ~= prev then
		f:write(string.format("%4d %s\n", i, row))
		f:flush()
		prev = row
	end
	emu.frameadvance()
end
f:close()
client.exit()
