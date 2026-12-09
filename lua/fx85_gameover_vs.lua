-- fx85_gameover_vs.lua: the versus game over in the original. From the
-- title: Start, the mode menu, Down once, Start (VS PLAY), the
-- character card (Start picks). In play P1's deadline row (grid row 11
-- at $7FD2B0, WRAM offset 0x1D2B0) is filled so the next landing loses
-- the round; the match is first to two, so it is done twice; then at
-- CONTINUE? (versus form, $04DC != 0) Down and Start answer NO, and
-- the screen that follows (8F:E842, sub_0FBBF9) is shot every 8 frames
-- with graphics dumps. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "govs.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
say(string.format("menu up after %d Starts", guard))
lib.press("Down", 4)
lib.wait(16)
lib.press("Start", 4)
-- The character card: pick.
lib.wait(240)
lib.press("Start", 4)
lib.wait(900)
say(string.format("in play: 0A48=%d 0824=%d 0822=%d 0852=%d", rd(0x0A48), rd(0x0824), rd(0x0822), rd(0x0852)))
client.screenshot(lib.OUT .. "govs_play.png")

local frame = 0
local lost = 0
local answered = false
local dumped = {}
for i = 1, 700 do
	-- Lose the round: the match is first to two, so the row is filled
	-- three times over the first 1200 frames, whatever state the game
	-- is in (a fill during a card or a fade does nothing).
	if lost < 3 and frame % 480 == 240 then
		for c = 0, 7 do wr(0x1D2B0 + c * 2, 0x0001) end
		lost = lost + 1
		say(string.format("f%04d deadline row filled (%d)", frame, lost))
	end
	-- CONTINUE? (the versus form waits for ever): NO, late enough that
	-- both losses have happened.
	if not answered and frame >= 3200 then
		lib.press("Down", 4)
		lib.wait(20)
		lib.press("Start", 4)
		answered = true
		say(string.format("f%04d answered NO", frame))
	end
	say(string.format("f%04d 0838=%04X 04DC=%d 04DA=%d 04D6=%d 0994=%04X 0ABC=%d 0ABE=%d brt=%d",
	                  frame, rd(0x0838), rd(0x04DC), rd(0x04DA), rd(0x04D6),
	                  rd(0x0994), rd(0x0ABC), rd(0x0ABE), rd(0x0384)))
	client.screenshot(lib.OUT .. string.format("govs_%04d.png", frame))
	if answered and not dumped[1] then dumped[1] = true lib.dump_gfx_state("govs_a") end
	if answered and frame % 400 == 0 and not dumped[frame] then dumped[frame] = true lib.dump_gfx_state("govs_" .. frame) end
	lib.wait(8)
	frame = frame + 8
end
f:close()
client.exit()
