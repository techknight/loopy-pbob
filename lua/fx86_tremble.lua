-- fx86_tremble.lua: the pre-compress tremble in the original. From the
-- title: Start, the mode menu, Start (1P PLAY), Start (FROM THE
-- BEGINNING). In play, $08D2 (shots until the compress) is set to 3 and
-- a shot is fired, so the landing takes it to 2 -- the first value
-- sub_00D2E4 (80:D2E4..D32F) treats as "under 3": $0834 = 9 and the
-- delayed sound $09, and from then on $08A6 = 2 except on the frames
-- where ($08AA & (8 * $08D2 - 1)) == 0. sub_0083E5 adds $08A6 to the
-- field's twelve OPT words each frame, and the OBJ rows 11-13 and the
-- glint subtract it from their y. Every frame is logged; the frames
-- around the transition and around each twitch are shot, so the
-- offset can be measured off the pictures. Verification of a code
-- reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "tremble.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function line(tag, fr)
	say(string.format("%s f%04d 08D2=%d 08A6=%d 08AA=%d 0834=%d 0832=%02X 0830=%d 0852=%d 08CA=%d",
	                  tag, fr, rd(0x08D2), rd(0x08A6), rd(0x08AA), rd(0x0834),
	                  rd(0x0832), rd(0x0830), rd(0x0852), rd(0x08CA)))
end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
say(string.format("menu up after %d Starts", guard))
lib.press("Start", 4)
lib.wait(90)
lib.press("Start", 4)
lib.wait(700)
say(string.format("in play: 0A48=%d 0992=%d 0852=%d 08D2=%d", rd(0x0A48), rd(0x0992), rd(0x0852), rd(0x08D2)))
client.screenshot(lib.OUT .. "tremble_play.png")

-- Three shots to go; the first landing makes it two.
wr(0x08D2, 3)
local fr = 0
local shots = 0
local shot_every = 0     -- shoot every frame while nonzero
local prev_a6 = -1
local prev_d2 = rd(0x08D2)
lib.press("B", 4)
fr = fr + 6
while fr < 1400 do
	line("t", fr)
	local a6, d2 = rd(0x08A6), rd(0x08D2)
	local shoot = false
	if d2 ~= prev_d2 then
		say(string.format("  08D2 %d -> %d at f%04d", prev_d2, d2, fr))
		shot_every = 40
	end
	if a6 ~= prev_a6 then
		say(string.format("  08A6 %d -> %d at f%04d", prev_a6, a6, fr))
		shoot = true
	end
	if shot_every > 0 then
		shoot = true
		shot_every = shot_every - 1
	end
	if shoot then
		client.screenshot(lib.OUT .. string.format("tremble_%04d.png", fr))
	end
	prev_a6, prev_d2 = a6, d2
	-- Once the shot has settled (state 0), the next one, up to three:
	-- 2 left, 1 left, then the compress itself.
	if rd(0x0852) == 0 and shots < 3 and fr > 200 * (shots + 1) then
		lib.press("B", 4)
		fr = fr + 6
		shots = shots + 1
		say(string.format("  shot %d fired at f%04d", shots + 1, fr))
	else
		lib.wait(1)
		fr = fr + 1
	end
end
f:close()
client.exit()
