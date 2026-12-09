-- fx83_gameover_1p.lua: the 1P game over with no credit left, in the
-- original. From the title: Start, the mode menu, Start (1P PLAY).
-- In play, $0B04 (credits) is set to 0 and $098E (the deadline) to
-- $8000 with the shot idle, which is the loss; then the screens that
-- follow -- the grey fade, whatever the continue screen becomes with
-- no credit (8F:B3B1: sub_0FB51B, the password), and on to RESULTS --
-- are shot every 8 frames for 1800 frames, with a full graphics dump
-- at three points. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "go1p.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
say(string.format("menu up after %d Starts", guard))
lib.press("Start", 4)
-- WHERE TO START?: FROM THE BEGINNING.
lib.wait(90)
lib.press("Start", 4)
-- Into play: the round card, then the field.
lib.wait(700)
say(string.format("in play: 0A48=%d 0992=%d 0B04=%d 0852=%d", rd(0x0A48), rd(0x0992), rd(0x0B04), rd(0x0852)))
client.screenshot(lib.OUT .. "go1p_play.png")
wr(0x0B04, 0)
-- The loss: sub_00C0EA ORs the eight cells of grid row 11 at
-- $7FD2B0..BF (WRAM offset 0x1D2B0) and any bubble there ends the
-- round. A bubble in each, then the next landing (the hurry-up's
-- auto-fire at the latest) finds them.
for c = 0, 7 do wr(0x1D2B0 + c * 2, 0x0001) end
say("deadline row filled")

local frame = 0
local dumps = { [240] = "go1p_a", [600] = "go1p_b", [1000] = "go1p_c", [1500] = "go1p_d" }
for i = 1, 225 do
	say(string.format("f%04d 0838=%04X 098E=%04X 04DC=%d 04DA=%d 0B04=%d 051A=%d 0366=%d 2100brt=%d",
	                  frame, rd(0x0838), rd(0x098E), rd(0x04DC), rd(0x04DA), rd(0x0B04),
	                  rd(0x051A), rd(0x0366), rd(0x0384)))
	client.screenshot(lib.OUT .. string.format("go1p_%04d.png", frame))
	if dumps[frame] then lib.dump_gfx_state(dumps[frame]) end
	lib.wait(8)
	frame = frame + 8
end
f:close()
client.exit()
