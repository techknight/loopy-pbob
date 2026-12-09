-- fx91_row11.lua: rows 11-13 on the original. Bubbles below row 10 are not
-- on the BG: sub_00F6F2 (80:F6F2) and sub_05E25C (85:E25C) draw them as OAM
-- at x = $80:F6B3[...] + 12 * column, y = base + 12 * (row - 11), with the
-- +6 stagger taken from $0856. This fires straight up with no aiming until a
-- bubble rests in row 11, then logs the rows and the OAM entries in those
-- lines and shoots the frames around it, to compare the sprite row with the
-- BG rows above it. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "row11.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local GRID = 0x1D200

local function row(r)
	local t = {}
	for c = 0, 7 do t[#t + 1] = string.format("%X", rd(GRID + r * 0x10 + c * 2) % 16) end
	return table.concat(t)
end

local function row_used(r)
	for c = 0, 7 do
		if rd(GRID + r * 0x10 + c * 2) ~= 0 then return true end
	end
	return false
end

-- The OAM shadow as sub_05DF36 fills it: a word of (y << 8 | x) at $0112,Y
-- and a word of tile and attributes at $0114,Y, four bytes an entry.
local function oam(tag)
	for i = 0, 127 do
		local xy = rd(0x0112 + i * 4)
		local y, x = math.floor(xy / 256), xy % 256
		if y >= 0x9C and y <= 0xC0 then
			say(string.format("%s oam[%d] x=%d y=%d attr=%04X", tag, i, x, y, rd(0x0114 + i * 4)))
		end
	end
end

client.speedmode(800)
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
lib.press("Start", 4)
lib.wait(90)
lib.press("Start", 4)
lib.wait(700)
say(string.format("in play: 0992=%d 0856=%d 0852=%d", rd(0x0992), rd(0x0856), rd(0x0852)))
client.screenshot(lib.OUT .. "row11_start.png")

-- First with the tremble ruled out: $08D2 is 8 at the start of a round, so
-- $08A6 stays 0 and the BG is not lifted. Three yellows (code 3) poked into
-- row 11, shot one to a few frames on, then taken back out before play goes on.
say(string.format("poke: 08D2=%d 08A6=%d 0856=%d", rd(0x08D2), rd(0x08A6), rd(0x0856)))
for _, c in ipairs({ 1, 4, 6 }) do
	memory.write_u16_le(0x1D2B0 + c * 2, 3, "WRAM")
end
for i = 0, 3 do
	emu.frameadvance()
	client.screenshot(string.format("%srow11_poke%d.png", lib.OUT, i))
	say(string.format("poke f+%d 08A6=%d 08D2=%d", i, rd(0x08A6), rd(0x08D2)))
	oam("poke f+" .. i)
end
for _, c in ipairs({ 1, 4, 6 }) do
	memory.write_u16_le(0x1D2B0 + c * 2, 0, "WRAM")
end

local frames, hit = 0, false
while frames < 30000 do
	if row_used(11) then hit = true break end
	if frames % 90 < 2 then joypad.set({ B = true }, 1) end
	emu.frameadvance()
	frames = frames + 1
end
say(string.format("row 11 occupied: %s after %d frames; 0856=%d 0852=%d 08A6=%d", tostring(hit), frames, rd(0x0856), rd(0x0852), rd(0x08A6)))
for r = 0, 13 do say(string.format("row %2d %s", r, row(r))) end
for i = 0, 8 do
	client.screenshot(string.format("%srow11_%02d.png", lib.OUT, i))
	if i == 0 or i == 2 or i == 8 then oam("f+" .. i) end
	emu.frameadvance()
end
f:close()
client.exit()
