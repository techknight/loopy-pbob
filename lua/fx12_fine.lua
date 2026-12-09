-- fx12_fine.lua: fine aiming and wall bounce.
--
-- Cases:
--   rtapN   N shoulder-R taps (2 on / 4 off) -> does each tap commit one
--           1.40625-degree step (unlike short d-pad taps)?
--   ltap8   8 short d-pad Right taps (4 on / 6 off) -> do repeated taps
--           accumulate, or does the ramp deadzone eat each one?
--   lsnapR20  aim Right 20 frames, settle, one L tap -> snap-to-centre?
--   bounce  hold Right 60 (pinned steep), fire, 70 recorded frames ->
--           wall-bounce arithmetic from the position trace.
-- Per case: aim vars at fire + WRAM 0x0000-0x1000 per flight frame.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local bin = assert(io.open(lib.OUT .. "fx12_trace.bin", "wb"))
local csv = assert(io.open(lib.OUT .. "fx12_cases.csv", "w"))
csv:write("case,frames,ba,c2,bc\n")

local function record_case(name, nframes, setup)
	savestate.load(lib.OUT .. "level1.State")
	lib.wait(130)
	setup()
	lib.wait(12)
	csv:write(string.format("%s,%d,%d,%d,%d\n", name, nframes,
		memory.read_u8(0x8BA, "WRAM"),
		memory.read_u16_le(0x8C2, "WRAM"),
		memory.read_u16_le(0xBC, "WRAM")))
	lib.press("B", 4)
	for _ = 1, nframes do
		emu.frameadvance()
		bin:write(memory.read_bytes_as_binary_string(0, 0x1000, "WRAM"))
	end
end

for _, n in ipairs({ 1, 2, 3, 4, 6, 8, 12, 24, 48 }) do
	record_case("rtap" .. n, 18, function()
		for _ = 1, n do
			lib.wait(2, { R = true })
			lib.wait(4)
		end
	end)
end

record_case("dtap8", 18, function()
	for _ = 1, 8 do
		lib.wait(4, { Right = true })
		lib.wait(6)
	end
end)

record_case("lsnapR20", 18, function()
	lib.wait(20, { Right = true })
	lib.wait(12)
	lib.wait(2, { L = true })
end)

record_case("bounce", 70, function()
	lib.wait(60, { Right = true })
end)

bin:close()
csv:close()
console.log("fx12 done")
client.exit()
