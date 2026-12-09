-- fx51_vsending.lua: reach the VERSUS ending (sub_0FBBF9) and record it.
--
-- It plays only once every opponent has been beaten -- `$0ABC | $0ABE`
-- reaching 11 at 8F:E7DA -- which is an hour of play away. So the match
-- is decided by hand instead: set the computer's level to 10, hand P1
-- the round with the loser bits ($0994, bit 1 = P2 lost) and give it the
-- win it needs ($095C), and the ordinary path does the rest -- the card
-- closes on the computer's loss, takes the level to 11, and falls
-- through to the ending.
--
-- Snes9x core (WRAM only). Output to lua/out/vse2_*.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local W = {
	versus = 0x0824, intro = 0x098C, loser = 0x0994,
	win1 = 0x095C, win2 = 0x095E, abc = 0x0ABC, abe = 0x0ABE,
	d2 = 0x04D2, d6 = 0x04D6, d8 = 0x04D8, da = 0x04DA, e6 = 0x04E6,
	bg1 = 0x0362, bg2 = 0x0364, bg3 = 0x0366, bright = 0x0384,
}

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "vsending.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local names = {}
for k in pairs(W) do names[#names + 1] = k end
table.sort(names)

local function snapshot(tag)
	local parts = {}
	for _, k in ipairs(names) do
		parts[#parts + 1] = string.format("%s=%04X", k, rd(W[k]))
	end
	say(string.format("[%s] f=%d %s", tag, emu.framecount(),
	                  table.concat(parts, " ")))
end

-- Into VS PLAY against the computer.
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")
lib.wait(30)
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(150)
lib.press("Start", 4)
lib.wait(240)
snapshot("card")

-- Wait for the round proper, then stack the deck.
while rd(W.intro) ~= 0 do
	emu.frameadvance()
end
lib.wait(60)
wr(W.abe, 10)          -- the last opponent
wr(W.win1, 1)          -- one win already banked; this round is the second
snapshot("stacked")
wr(W.loser, 2)         -- P2 lost: end the round in P1's favour
say("forced the round at frame " .. emu.framecount())

local shots, dumps = 0, 0
local seen = 0
for i = 1, 40000 do
	emu.frameadvance()
	if i % 60 == 0 then
		snapshot("t" .. i)
	end
	-- 8F:BCEC seeds $04DA with 0xDC on the way into the ending; that
	-- plus the versus flag still set is a good enough marker.
	if seen == 0 and rd(W.da) == 0x00DC then
		seen = i
		say("ending starts at frame " .. emu.framecount())
	end
	if seen ~= 0 and (i - seen) % 120 == 0 and shots < 60 then
		shots = shots + 1
		client.screenshot(string.format("%svse2_%02d.png", lib.OUT, shots))
		if shots == 2 or shots == 30 or shots == 50 then
			dumps = dumps + 1
			lib.dump_gfx_state(string.format("vse2_st%02d", shots))
		end
	end
	if seen ~= 0 and shots >= 60 then
		break
	end
end
snapshot("end")
say("done shots=" .. shots)
f:close()
client.exit()
