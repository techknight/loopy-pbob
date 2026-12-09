-- fx80_1pwin.lua: the default crew's WIN dance in 1P, live (Phase 6).
-- fx79's first section tried the round-skip trick with one colour and
-- the shot did not pop; this does what fx19 does -- reload level1.State
-- and try each colour until the round clears -- then logs the same 240
-- frames from $0906 going nonzero (channel frames, the sway $0918 and
-- its direction $0914, OAM groups 17-20) into endscripts_1pwin.log,
-- which tools/crewcheck.py reads beside fx79's log.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "endscripts_1pwin.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function group(slot)
	local out = {}
	for k = 0, 3 do
		local o = 0x0112 + slot * 16 + k * 4
		out[#out + 1] = string.format("%04X/%04X", rd(o), rd(o + 2))
	end
	return table.concat(out, " ")
end

local GRID, COUNT = 0x1D200, 0x08A2
local STATE = lib.OUT .. "level1.State"

local function try_colour(colour)
	savestate.load(STATE)
	lib.wait(120)
	for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
	memory.write_u8(GRID + 6, colour, "WRAM")
	memory.write_u8(GRID + 8, colour, "WRAM")
	memory.write_u16_le(COUNT, 2, "WRAM")
	memory.write_u8(0x08D2, 9, "WRAM")
	lib.press("B", 4)
	for _ = 1, 600 do
		if rd(0x0906) ~= 0 then return true end
		if rd(COUNT) > 3 then return false end   -- it stuck: wrong colour
		emu.frameadvance()
	end
	return rd(0x0906) ~= 0
end

local cleared = false
for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
	if try_colour(colour) then
		say("== 1pwin colour " .. colour)
		cleared = true
		break
	end
end
if cleared then
	for n = 0, 239 do
		say(string.format("1pwin n%03d 0906=%04X 0994=%04X A=%02X/%02X B=%02X/%02X sway=%04X/%04X dir=%04X/%04X lift=%04X id=%04X/%04X lag=%d tA=%04X/%04X tB=%04X/%04X",
		                  n, rd(0x0906), rd(0x0994), rd(0x0928), rd(0x092A),
		                  rd(0x0938), rd(0x093A), rd(0x0918), rd(0x091A),
		                  rd(0x0914), rd(0x0916), rd(0x0910), rd(0x08FE), rd(0x0900),
		                  emu.islagged() and 1 or 0,
		                  rd(0x0924), rd(0x0926), rd(0x0934), rd(0x0936)))
		for _, g in ipairs({ 17, 18, 19, 20 }) do
			say(string.format("1pwin n%03d g%02d %s", n, g, group(g)))
		end
		if n == 30 or n == 75 or n == 120 then
			client.screenshot(string.format("%ses_1pwin_%03d.png", lib.OUT, n))
		end
		emu.frameadvance()
	end
else
	say("== 1pwin: no colour cleared the round")
end
say("done")
f:close()
client.exit()
