-- fx95_demo1_jp.lua: attract demo 1 in the JP original (fx87 under its own names) -- the round-1 replay
-- with its HOW TO PLAY panel (sub_05E970 / sub_05EAEF, $0A6E == 1).
-- From power-on the intro and the title run and the title times out
-- into demo 1 on its own; nothing is pressed. Once $0A6E reads 1 the
-- screen is shot every 20 frames until the demo ends ($0A6E leaves 1),
-- with a full graphics dump at three points and the panel's WRAM
-- ($0A74 caption index, $0A76 countdown, $0A78 fire-sprite hold, the
-- BG scroll shadows $0368/$036A/$036C) logged each shot. Verification
-- of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "demo1_jp.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local guard = 0
while rd(0x0A6E) ~= 1 and guard < 6000 do
	lib.wait(1)
	guard = guard + 1
end
say(string.format("demo 1 up after %d frames: 0A6E=%d 0A70=%04X 0992=%d", guard, rd(0x0A6E), rd(0x0A70), rd(0x0992)))
local fr = 0
local dumps = { [40] = "demo1jp_a", [400] = "demo1jp_b", [1200] = "demo1jp_c" }
while rd(0x0A6E) == 1 and fr < 4000 do
	if fr % 20 == 0 then
		say(string.format("f%04d 0A74=%d 0A76=%d 0A78=%d 0368=%04X 036A=%04X 036C=%04X 0852=%d 08A2=%d",
		                  fr, rd(0x0A74), rd(0x0A76), rd(0x0A78), rd(0x0368), rd(0x036A), rd(0x036C),
		                  rd(0x0852), rd(0x08A2)))
		client.screenshot(lib.OUT .. string.format("demo1jp_%04d.png", fr))
	end
	if dumps[fr] then lib.dump_gfx_state(dumps[fr]) end
	lib.wait(1)
	fr = fr + 1
end
say(string.format("demo 1 over at f%04d: 0A6E=%d", fr, rd(0x0A6E)))
f:close()
client.exit()
