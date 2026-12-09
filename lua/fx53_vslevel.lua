-- fx53_vslevel.lua: the two-human LEVEL SELECT (sub_0FED2E) and, after a
-- match, the two-human TALLY (sub_0FE557).
--
-- Menu -> VS PLAY -> 1P VS 2P is the only way in. Logs the screen's own
-- variables -- $04DA/$04DC the two cursors, $04DE/$04E2 the picked flags
-- and their $04E0/$04E4 blink counters, $0A42/$0A44 the levels it writes
-- -- and shoots the screen as each cursor moves and each player picks.
--
-- Screenshots to lua/out/vl_*.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vslevel.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

local function snap(tag)
	say(string.format("[%s] f=%d cur=%04X/%04X pick=%04X/%04X "
	                  .. "blink=%04X/%04X lvl=%04X/%04X hold=%04X "
	                  .. "wins=%04X/%04X tot=%04X 051A=%04X",
	                  tag, emu.framecount(), rd(0x04DA), rd(0x04DC),
	                  rd(0x04DE), rd(0x04E2), rd(0x04E0), rd(0x04E4),
	                  rd(0x0A42), rd(0x0A44), rd(0x04D6),
	                  rd(0x0960), rd(0x0962), rd(0x096C), rd(0x051A)))
end

-- Intro/copyright, then the title.
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")

-- 1P PLAY / VS PLAY / ... : one Down, select.
lib.wait(30)
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(120)

-- OPPONENT? COMPUTER / 1P VS 2P: take the second.
lib.press("Down", 4)
lib.wait(30)
client.screenshot(lib.OUT .. "vl_opponent.png")
lib.press("Start", 4)
lib.wait(120)

-- The level select. Sit on it first, then walk P1's cursor across.
for i = 1, 4 do
	lib.wait(30)
	snap("idle" .. i)
	client.screenshot(string.format("%svl_idle_%02d.png", lib.OUT, i))
end
for i = 1, 4 do
	lib.press("Right", 4)
	lib.wait(30)
	snap("p1right" .. i)
	client.screenshot(string.format("%svl_p1r_%02d.png", lib.OUT, i))
end
for i = 1, 2 do
	lib.press("Left", 4)
	lib.wait(30)
	snap("p1left" .. i)
	client.screenshot(string.format("%svl_p1l_%02d.png", lib.OUT, i))
end

-- P1 picks; the blink runs for a few frames before P2 has answered.
lib.press("Start", 4)
for i = 1, 10 do
	lib.wait(4)
	snap("p1pick" .. i)
	client.screenshot(string.format("%svl_p1pick_%02d.png", lib.OUT, i))
end
lib.wait(60)
snap("p1done")
client.screenshot(lib.OUT .. "vl_p1done.png")

-- P2 answers on pad 2.
local function press2(btn, hold)
	for _ = 1, (hold or 4) do
		joypad.set({ [btn] = true }, 2)
		emu.frameadvance()
	end
	lib.wait(2)
end
for i = 1, 2 do
	press2("Right")
	lib.wait(30)
	snap("p2right" .. i)
	client.screenshot(string.format("%svl_p2r_%02d.png", lib.OUT, i))
end
press2("Start")
for i = 1, 12 do
	lib.wait(8)
	snap("p2pick" .. i)
	client.screenshot(string.format("%svl_p2pick_%02d.png", lib.OUT, i))
end

-- Both picked: 90 frames, then the fade out into the round.
for i = 1, 12 do
	lib.wait(10)
	snap("hold" .. i)
	client.screenshot(string.format("%svl_hold_%02d.png", lib.OUT, i))
end
lib.dump("VRAM", lib.OUT .. "vl_vram.bin")
for i = 1, 6 do
	lib.wait(60)
	snap("round" .. i)
	client.screenshot(string.format("%svl_round_%02d.png", lib.OUT, i))
end

say("done")
f:close()
client.exit()
