-- fx52_crew.lua: the launcher crew a COMPUTER opponent plays with.
--
-- Walks the menu into VS PLAY -> OPPONENT? COMPUTER and sits in the round
-- logging, per player, the character id ($08FE/$0900), both script
-- channels ($0928 A frame, $0938 B frame, $08FA crank pose, $0930
-- cranking) and the OAM shadow groups the crew draws into -- 19 for
-- channel B, 20 for channel A, 17 for the hatch and the lose extras.
--
-- The OAM shadow is WRAM, so Snes9x is enough. Screenshots to
-- lua/out/crew_*.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "crew.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

-- $0112,Y with Y = group * 16: four {y|x, tile|attr} pairs.
local function group(slot)
	local out = {}
	for k = 0, 3 do
		local o = 0x0112 + slot * 16 + k * 4
		out[#out + 1] = string.format("%04X/%04X", rd(o), rd(o + 2))
	end
	return table.concat(out, " ")
end

local function snap(tag)
	say(string.format("[%s] f=%d id=%04X/%04X aframe=%04X/%04X "
	                  .. "bframe=%04X/%04X crank=%04X/%04X crk=%04X/%04X",
	                  tag, emu.framecount(),
	                  rd(0x08FE), rd(0x0900), rd(0x0928), rd(0x092A),
	                  rd(0x0938), rd(0x093A), rd(0x08FA), rd(0x08FC),
	                  rd(0x0930), rd(0x0932)))
	-- Versus slots come from $85:C2BA / $80:EB46 index $0824*2|$0822:
	-- P1 crew 13/14, P2 crew 15/16, hatches 9 and 11.
	for _, g in ipairs({ 9, 11, 13, 14, 15, 16 }) do
		say(string.format("       g%02d %s", g, group(g)))
	end
end

-- Intro/copyright, then the title: mash Start until the mode menu is up
-- ($0520 is its item count, zero everywhere else).
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")

-- 1P PLAY / VS PLAY / CHALLENGE / OPTION: one Down, select.
lib.wait(30)
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(120)
client.screenshot(lib.OUT .. "crew_opponent.png")
say(string.format("[opponent] abc=%04X abe=%04X", rd(0x0ABC), rd(0x0ABE)))

-- OPPONENT? COMPUTER / 1P VS 2P: COMPUTER is where the cursor starts.
lib.press("Start", 4)
lib.wait(60)
say(string.format("[picked] abc=%04X abe=%04X", rd(0x0ABC), rd(0x0ABE)))
for i = 1, 6 do
	lib.wait(60)
	client.screenshot(string.format("%screw_card_%02d.png", lib.OUT, i))
end

-- The character's art: sub_05BEF3 DMAs its whole block to VRAM word
-- $7800, so the 128 tiles there are what the extractor must decode.
lib.dump("VRAM", lib.OUT .. "crew_vram.bin", 0xF000, 0x1000)

-- Into the round. Sit still first so both crews idle, then crank and
-- fire so the throw and the wheel show up too.
for i = 1, 10 do
	lib.wait(30)
	snap("idle" .. i)
	client.screenshot(string.format("%screw_idle_%02d.png", lib.OUT, i))
end
for i = 1, 8 do
	lib.wait(6, { Left = true })
	snap("crank" .. i)
	client.screenshot(string.format("%screw_crank_%02d.png", lib.OUT, i))
end
for i = 1, 12 do
	lib.press("B", 4)
	lib.wait(6)
	snap("fire" .. i)
	client.screenshot(string.format("%screw_fire_%02d.png", lib.OUT, i))
end
for i = 1, 20 do
	lib.wait(45)
	snap("play" .. i)
	if i % 4 == 0 then
		client.screenshot(string.format("%screw_play_%02d.png",
		                                lib.OUT, i))
	end
end

say("done")
f:close()
client.exit()
