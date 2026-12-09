-- fx61_aim.lua: the rotating pointer at every aim, including the pins.
--
-- sub_00AC60 rebuilds the pointer from $08BA every frame, so poking that
-- one word and letting the frame run gives a clean reference for any aim
-- without having to steer there. The port's own index is
-- ((64 + aim) ^ 0x7F) & 0x7F against the original's ($08BA ^ 0x7F) &
-- 0x7F, so $08BA = 64 + aim and the two can be compared value for value.
-- The pins are 4 and 0x7C (80:BEC1..BF34).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "aim.log", "w"))

savestate.load(lib.OUT .. "level1.State")
lib.wait(30)

for _, v in ipairs({ 4, 20, 36, 52, 64, 76, 92, 108, 124 }) do
	for _ = 1, 3 do
		wr(0x08BA, v)
		emu.frameadvance()
	end
	f:write(string.format("[%03d] 08BA=%d\n", v, rd(0x08BA)))
	client.screenshot(string.format("%saim_%03d.png", lib.OUT, v))
end
f:close()
console.log("fx61: done")
client.exit()
