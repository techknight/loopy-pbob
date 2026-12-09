-- fx89_demo1_replay.lua: demo 1's input replay in the original, frame by
-- frame from the moment $0A6E reads 1: the lead-in $0A7E, the script
-- pointer $0A80/$0A82, the pad regs $0828/$082A, the shot state $0852,
-- the bubble count $08A2, the intro $098C and the aim $084A/$0848; the
-- live grid ($7FD200, 0x200 bytes) is dumped once the field is built.
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "demo1_replay.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local guard = 0
while rd(0x0A6E) ~= 1 and guard < 6000 do
	lib.wait(1)
	guard = guard + 1
end
say(string.format("demo 1 up after %d frames", guard))
local dumped = false
for fr = 0, 420 do
	say(string.format("f%04d 0A7E=%d 0A80=%04X 0A82=%04X 0A84=%04X 0828=%04X 082A=%04X 0852=%d 08A2=%d 098C=%d 0846=%04X 0848=%04X 084A=%04X",
	                  fr, rd(0x0A7E), rd(0x0A80), rd(0x0A82), rd(0x0A84), rd(0x0828), rd(0x082A),
	                  rd(0x0852), rd(0x08A2), rd(0x098C), rd(0x0846), rd(0x0848), rd(0x084A)))
	if not dumped and rd(0x08A2) >= 31 then
		local g = assert(io.open(lib.OUT .. "demo1_grid.bin", "wb"))
		g:write(memory.read_bytes_as_binary_string(0x1D200, 0x200, "WRAM"))
		g:close()
		dumped = true
		say("grid dumped at f" .. fr)
	end
	lib.wait(1)
end
f:close()
client.exit()
