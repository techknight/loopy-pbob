-- fx46_vsend.lua: play a versus round out and watch the end sequence --
-- the two fields fading (the loser's greys, the winner's is taken away)
-- and then the LOSE / WIN banners flying in.
--
-- Logs $0994 (loser bits), $09E8/$09EA (fade counters), $09EC/$09EE
-- (which way each field goes, then the motion each banner rolls) and
-- $09F0..$09F6 (both banners' positions) every frame of the sequence,
-- with a screenshot every few frames.
--
-- Snes9x core (WRAM only). Screenshots to lua/out/vse_*.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local W = {
	loser = 0x0994, fade1 = 0x09E8, fade2 = 0x09EA,
	kind1 = 0x09EC, kind2 = 0x09EE,
	x1 = 0x09F0, x2 = 0x09F2, y1 = 0x09F4, y2 = 0x09F6,
	win1 = 0x095C, win2 = 0x095E, tot1 = 0x0960, tot2 = 0x0962,
}

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vsend.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

local function snap(tag)
	local names = {}
	for k in pairs(W) do names[#names + 1] = k end
	table.sort(names)
	local parts = {}
	for _, k in ipairs(names) do
		parts[#parts + 1] = string.format("%s=%04X", k, rd(W[k]))
	end
	say(string.format("[%s] f=%d %s", tag, emu.framecount(),
	                  table.concat(parts, " ")))
end

-- Into the mode menu, then VS PLAY, then through the setup screens.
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
lib.wait(90)
for _ = 1, 6 do
	lib.press("Start", 4)
	lib.wait(90)
end

-- Fire straight up over and over: player 1 fills its own field and the
-- deadline row ends the round.
local shots = 0
while rd(W.loser) == 0 and shots < 400 do
	lib.press("B", 4)
	lib.wait(20)
	shots = shots + 1
end
say(string.format("round decided after %d shots, loser=%04X", shots,
                  rd(W.loser)))
snap("decided")

-- The whole end sequence: the fade, the pause, then 180 frames of
-- banner. Log every frame, shoot every four.
for i = 1, 460 do
	snap("end" .. i)
	if i % 4 == 0 then
		client.screenshot(string.format("%svse_%03d.png", lib.OUT, i))
	end
	emu.frameadvance()
end

say("done")
f:close()
client.exit()
