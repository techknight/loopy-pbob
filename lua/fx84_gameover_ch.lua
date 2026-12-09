-- fx84_gameover_ch.lua: CHALLENGE RECORD's game over in the original.
-- From the title: Start, the mode menu, Down twice, Start. In play the
-- deadline row (grid row 11 at $7FD2B0, WRAM offset 0x1D2B0) is filled
-- so the next landing loses the round, and the screens that follow are
-- shot every 8 frames for 2400 frames, with graphics dumps at four
-- points. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "goch.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
say(string.format("menu up after %d Starts", guard))
for _ = 1, 2 do lib.press("Down", 4) lib.wait(16) end
lib.press("Start", 4)
lib.wait(700)
say(string.format("in play: 0A48=%d 0992=%d 0852=%d", rd(0x0A48), rd(0x0992), rd(0x0852)))
client.screenshot(lib.OUT .. "goch_play.png")
for c = 0, 7 do wr(0x1D2B0 + c * 2, 0x0001) end
say("deadline row filled")

local frame = 0
local answered = false
local dumps = { [400] = "goch_a", [800] = "goch_b", [1200] = "goch_c", [1800] = "goch_d" }
for i = 1, 300 do
	-- CONTINUE? up (the versus form, $04DC = 5, waits for ever): NO.
	if not answered and frame >= 640 then
		lib.press("Down", 4)
		lib.wait(20)
		lib.press("Start", 4)
		answered = true
		say(string.format("f%04d answered NO", frame))
		dumps[frame + 200] = "goch_no1"
		dumps[frame + 600] = "goch_no2"
	end
	say(string.format("f%04d 0838=%04X 04DC=%d 04DA=%d 04D4=%d 051A=%d 0366=%d brt=%d",
	                  frame, rd(0x0838), rd(0x04DC), rd(0x04DA), rd(0x04D4),
	                  rd(0x051A), rd(0x0366), rd(0x0384)))
	client.screenshot(lib.OUT .. string.format("goch_%04d.png", frame))
	if dumps[frame] then lib.dump_gfx_state(dumps[frame]) end
	lib.wait(8)
	frame = frame + 8
end
f:close()
client.exit()
