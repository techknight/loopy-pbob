-- fx57_vswheel.lua: BOTH base wheels in a versus round.
--
-- loc_00D038 draws P2's wheel from the same fourteen words as P1's but
-- with the h-flip bit set and the destination columns reversed inside
-- the wheel's own eight-cell span, and 80:CF6C EORs its crank with $7E
-- first. None of that was ported, and none of it had ever been
-- measured. This walks the menu into VS PLAY -> COMPUTER, sits in the
-- round holding Left, and logs both cranks ($08B6 / $08B8) beside BG1
-- map rows 24-30 across the whole 32-cell width.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local ROW23 = 0x5EE0 * 2

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function vw(row, col)
	return memory.read_u16_le(ROW23 + (row - 23) * 64 + col * 2, "VRAM")
end

local f = assert(io.open(lib.OUT .. "vswheel.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")
lib.wait(30)
lib.press("Down", 4)    -- VS PLAY
lib.wait(30)
lib.press("Start", 4)
lib.wait(60)
lib.press("Start", 4)   -- OPPONENT? COMPUTER
lib.wait(420)           -- the character card, then into the round
lib.wait(180)

local function snap(tag)
	say(string.format("[%s] w1=%d w2=%d", tag, rd(0x08B6), rd(0x08B8)))
	for row = 24, 30 do
		local t = {}
		for col = 0, 31 do
			t[#t + 1] = string.format("%04X", vw(row, col))
		end
		say(string.format("  r%02d %s", row, table.concat(t, " ")))
	end
end

snap("idle")
for i = 1, 30 do
	lib.wait(1, { Left = true })
	snap("L" .. i)
	if i % 10 == 0 then
		client.screenshot(string.format("%svswheel_%02d.png", lib.OUT, i))
	end
end
for i = 1, 20 do
	lib.wait(1, { Right = true })
	snap("R" .. i)
end
f:close()
console.log("fx57: done")
client.exit()
