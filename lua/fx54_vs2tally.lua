-- fx54_vs2tally.lua: the TWO-HUMAN round tally -- sub_0FE860's last face,
-- $051A set and a loser flag on, with sub_0FE557's win percentages.
--
-- Menu -> VS PLAY -> 1P VS 2P, both players confirm on HANDICAP, then
-- neither presses anything: the hurry-up fires for both and the match
-- decides itself. Watch $04DE/$04E2 for the tally.
--
-- Logs the values sub_0FE557 computes ($051C/$051E the scaled wins,
-- $04EA/$04EC the two percentages, $04EE the game count) beside the raw
-- $0960/$0962/$096C they come from, which is what the port has to
-- reproduce. Screenshots to lua/out/vt2_*.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local W = {
	versus = 0x0824, round = 0x0992,
	win1 = 0x095C, win2 = 0x095E, tot1 = 0x0960, tot2 = 0x0962,
	games = 0x096C, loser = 0x0994,
	d6 = 0x04D6, da = 0x04DA, dc = 0x04DC, de = 0x04DE, e2 = 0x04E2,
	ea = 0x04EA, ec = 0x04EC, ee = 0x04EE,
	s51a = 0x051A, s51c = 0x051C, s51e = 0x051E,
	lvl1 = 0x0A42, lvl2 = 0x0A44, abc = 0x0ABC, abe = 0x0ABE,
	vs0 = 0x0132, e6 = 0x04E6,
}

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vs2tally.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

local names = {}
for k in pairs(W) do names[#names + 1] = k end
table.sort(names)

local function snap(tag)
	local parts = {}
	for _, k in ipairs(names) do
		parts[#parts + 1] = string.format("%s=%04X", k, rd(W[k]))
	end
	say(string.format("[%s] f=%d %s", tag, emu.framecount(),
	                  table.concat(parts, " ")))
end

local function press2(btn, hold)
	for _ = 1, (hold or 4) do
		joypad.set({ [btn] = true }, 2)
		emu.frameadvance()
	end
	lib.wait(2)
end

-- Into the mode menu, then VS PLAY, then 1P VS 2P.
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
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(150)
snap("handicap")

-- P1 takes the default level; P2 goes to the top of the range, so the
-- two sides do not play the identical deterministic round and draw.
lib.press("Start", 4)
lib.wait(30)
press2("Right")
lib.wait(20)
press2("Right")
lib.wait(20)
press2("Start")
lib.wait(200)
snap("round1")

-- Sit the match out. Neither pad is touched: the hurry-up auto-fire
-- plays both fields until one of them tops out.
local shots, dumps, seen = 0, 0, false
for i = 1, 120000 do
	emu.frameadvance()
	if i % 120 == 0 then
		snap("t" .. i)
	end
	if i % 600 == 0 then
		shots = shots + 1
		client.screenshot(string.format("%svt2_%03d.png", lib.OUT, shots))
	end
	-- $04DE/$04E2 mean "this player has picked" on HANDICAP and "this
	-- player lost" on the tally, so they are no use on their own.
	-- 8F:E8B0 is the tell: sub_0FE860 leaves $04E6 at 4 when both of
	-- the loser flags it was passed are clear -- HANDICAP -- and at 0
	-- when either is set, which is the tally.
	if not seen and rd(W.s51a) ~= 0 and rd(W.e6) == 0
	    and emu.framecount() > 3000 then
		seen = true
		say("tally up at frame " .. emu.framecount())
		snap("tally")
	end
	if seen and i % 15 == 0 and dumps < 20 then
		dumps = dumps + 1
		client.screenshot(string.format("%svt2c_%02d.png", lib.OUT,
		                                dumps))
		snap("tally" .. dumps)
		if dumps == 6 then
			lib.dump("VRAM", lib.OUT .. "vt2_vram.bin")
		end
	end
	if seen and dumps >= 20 then
		break
	end
end
snap("end")
say("done")
f:close()
client.exit()
