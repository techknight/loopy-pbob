-- fx96_demo3.lua: rotation demo 3 in the original, round 19, $0A6E == 3, the
-- first one the port plays (slot 2 is the versus demo it drops). It comes on
-- the second attract pass from power-on; nothing is pressed. Shot and logged
-- every 20 frames. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "demo3.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local guard = 0
while rd(0x0A6E) ~= 3 and guard < 20000 do
	lib.wait(1)
	guard = guard + 1
end
say(string.format("demo 3 up after %d frames: 0A6E=%d 0A70=%04X 0992=%d", guard, rd(0x0A6E), rd(0x0A70), rd(0x0992)))
local fr = 0
local dumps = {}
while rd(0x0A6E) == 3 and fr < 1300 do
	if fr % 20 == 0 then
		say(string.format("f%04d 0A74=%d 0A76=%d 0A78=%d 0368=%04X 036A=%04X 036C=%04X 0852=%d 08A2=%d",
		                  fr, rd(0x0A74), rd(0x0A76), rd(0x0A78), rd(0x0368), rd(0x036A), rd(0x036C),
		                  rd(0x0852), rd(0x08A2)))
		client.screenshot(lib.OUT .. string.format("demo3_%04d.png", fr))
	end
	if dumps[fr] then lib.dump_gfx_state(dumps[fr]) end
	lib.wait(1)
	fr = fr + 1
end
say(string.format("demo 3 over at f%04d: 0A6E=%d", fr, rd(0x0A6E)))
f:close()
client.exit()
