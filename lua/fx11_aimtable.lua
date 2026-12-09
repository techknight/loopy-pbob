-- fx11_aimtable.lua: sample the aim -> velocity mapping.
--
-- For each case: fresh savestate, hold Left/Right for N frames, settle,
-- fire, and record WRAM 0x0000-0x1000 for the first 18 flight frames.
-- Post-processing finds the shot slot (the ~4 px/frame ramp pair) per
-- run and pairs it with the aim state ($08B6/$08BA/$08C2/$BC) at fire.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local bin = assert(io.open(lib.OUT .. "fx11_trace.bin", "wb"))
local csv = assert(io.open(lib.OUT .. "fx11_cases.csv", "w"))
csv:write("case,dir,hold,b6,ba,c2,bc\n")

local holds = { 0, 2, 4, 6, 8, 12, 16, 20, 24, 28, 32, 40, 60, 90 }
local FRAMES = 18

for _, dir in ipairs({ "Right", "Left" }) do
	for _, hold in ipairs(holds) do
		savestate.load(lib.OUT .. "level1.State")
		lib.wait(130)
		if hold > 0 then lib.wait(hold, { [dir] = true }) end
		lib.wait(12)
		csv:write(string.format("%s_%d,%s,%d,%d,%d,%d,%d\n",
			dir, hold, dir, hold,
			memory.read_u8(0x8B6, "WRAM"),
			memory.read_u8(0x8BA, "WRAM"),
			memory.read_u16_le(0x8C2, "WRAM"),
			memory.read_u16_le(0xBC, "WRAM")))
		lib.press("B", 4)
		for _ = 1, FRAMES do
			emu.frameadvance()
			bin:write(memory.read_bytes_as_binary_string(0, 0x1000,
			                                             "WRAM"))
		end
	end
end
bin:close()
csv:close()
console.log("fx11 done")
client.exit()
