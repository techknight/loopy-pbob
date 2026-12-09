-- fx59_lose.lua: the launcher crew's LOSE animation, frame by frame.
--
-- sub_00EA96(1) is what a game over runs: $0906 = $FFFF, channel B on
-- $EA16 (frames 14/15 x8, hands up) and channel A on $EA5A (12-15 x4,
-- then a pointer word that makes $EA6C -- 16-19 x4 -- the loop point,
-- the tumble and lying down). Reaching it honestly means losing a
-- round, so this pokes exactly the eleven words that routine writes and
-- lets the ordinary stepper run.
--
-- Logs the OAM SHADOW as well as a screenshot: $0112 + group*16 holds
-- four {y<<8|x, tile|attr} pairs, and 1P's groups are B = 19, A = 20
-- ($80:E2D4) with the lose extras at 18 ($80:E2DC). That is the piece
-- geometry the port's pb_ln_rec has to reproduce, and it can be
-- compared exactly, which a screenshot cannot.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "lose.log", "w"))

local function group(slot)
	local out = {}
	for k = 0, 3 do
		local o = 0x0112 + slot * 16 + k * 4
		out[#out + 1] = string.format("%04X/%04X", rd(o), rd(o + 2))
	end
	return table.concat(out, " ")
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(30)

-- sub_00EA96 with A = 1 (the loser), Y = 0 (player 1).
wr(0x0906, 0xFFFF)
wr(0x092C, 0xEA16) wr(0x090C, 0xEA16)   -- channel B script + loop point
wr(0x091C, 0xEA5A) wr(0x0908, 0xEA5A)   -- channel A script + loop point
wr(0x0930, 0) wr(0x0920, 0)
wr(0x0934, 1) wr(0x0938, 1)
wr(0x0924, 1) wr(0x0928, 1) wr(0x0910, 1)

for i = 1, 48 do
	emu.frameadvance()
	f:write(string.format("[%02d] aframe=%d bframe=%d hid=%d\n",
	                      i, rd(0x0928), rd(0x0938), rd(0x0944)))
	for _, g in ipairs({ 16, 17, 18, 19, 20 }) do
		f:write(string.format("   g%02d %s\n", g, group(g)))
	end
	client.screenshot(string.format("%slose_%02d.png", lib.OUT, i))
end
f:close()
console.log("fx59: done")
client.exit()
