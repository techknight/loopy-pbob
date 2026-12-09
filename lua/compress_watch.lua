-- compress_watch.lua: fire repeatedly and watch how the engine models the
-- ceiling compress: grid dumps + screenshots per shot, plus the suspected
-- shots-remaining counter at $7E08D2.
--
-- Snes9x core (uses level1.State).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "compress.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)

for shot = 1, 14 do
	say(string.format("before shot %d: 08D2=%d count=%d", shot,
		memory.read_u8(0x08D2, "WRAM"),
		memory.read_u16_le(0x08A2, "WRAM")))
	lib.press("B", 4)
	lib.wait(300)
	local g = assert(io.open(string.format("%scmp_s%02d.bin", lib.OUT,
	                                       shot), "wb"))
	g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
	g:close()
	client.screenshot(string.format("%scmp_s%02d.png", lib.OUT, shot))
end
say("done")
f:close()
client.exit()
