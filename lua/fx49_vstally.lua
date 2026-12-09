-- fx49_vstally.lua: play a versus match against the computer badly enough
-- to lose it, and record the round tally / continue screen that follows.
--
-- The player never fires, so the hurry-up auto-fire tops the field up and
-- P1 loses both rounds; a computer match is first to two. The tally screen
-- is sub_0FE860 again, this time with $04DE/$04E2 (the loser bits the
-- caller passes in B4/B6) nonzero, so watch those to know when it is up.
--
-- Snes9x core (WRAM only). Screenshots to lua/out/vst_*.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local W = {
	versus = 0x0824, exit = 0x0838, round = 0x0992,
	win1 = 0x095C, win2 = 0x095E, tot1 = 0x0960, tot2 = 0x0962,
	games = 0x096C, loser = 0x0994,
	d2 = 0x04D2, d4 = 0x04D4, d6 = 0x04D6, d8 = 0x04D8,
	da = 0x04DA, dc = 0x04DC, de = 0x04DE, e0 = 0x04E0,
	e2 = 0x04E2, e4 = 0x04E4, e6 = 0x04E6, ea = 0x04EA, ec = 0x04EC,
	ee = 0x04EE, s51a = 0x051A, s51c = 0x051C, s51e = 0x051E,
	abc = 0x0ABC, abe = 0x0ABE, bg1 = 0x0362, bg3 = 0x0366,
}

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vstally.log", "w"))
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

-- Into the mode menu, then VS PLAY, then COMPUTER.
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
snapshot("opponent")
lib.press("Start", 4)
lib.wait(240)
snapshot("card")

-- Sit through the match. Nothing is pressed: the hurry-up fires for us
-- and P1 loses. Watch $04DE/$04E2 for the tally screen.
local shots, dumps, seen = 0, 0, false
for i = 1, 30000 do
	emu.frameadvance()
	if i % 30 == 0 then
		snapshot("t" .. i)
	end
	if i % 240 == 0 then
		shots = shots + 1
		client.screenshot(string.format("%svst_%03d.png", lib.OUT, shots))
	end
	local up = rd(W.de) ~= 0 or rd(W.e2) ~= 0
	if up and not seen then
		seen = true
		say("tally screen up at frame " .. emu.framecount())
	end
	-- Once it is up, shoot it often and dump the graphics state twice.
	if seen and i % 20 == 0 and dumps < 24 then
		dumps = dumps + 1
		client.screenshot(string.format("%svstc_%02d.png", lib.OUT, dumps))
		if dumps == 4 or dumps == 12 then
			lib.dump_gfx_state(string.format("vstc_st%02d", dumps))
		end
	end
	if seen and dumps >= 24 then
		break
	end
end
snapshot("end")
say("done")
f:close()
client.exit()
