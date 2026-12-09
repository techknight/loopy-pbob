-- fx66_shotballs.lua: the launcher's two ball sprites through one shot.
--
-- OAM 64 is the slot/shot ball ($085A/$085E/$0862) and OAM 65 the
-- on-deck one ($0866/$086A/$086E), both placed every frame by
-- sub_009EB2. 80:A153 and 80:A1F1 park OAM 64's Y at $E600 the moment a
-- shot sticks, and only the reload puts it back -- so there is a window
-- with NO ball in the slot while Bob walks the next one over, and at a
-- round end that window never closes, which is why both are gone for
-- the whole of a game over. This logs group 16 and $0910 (the hand-off
-- stage) a frame at a time so the port can model the same thing rather
-- than drawing the slot ball whenever nothing is in flight.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "shotballs.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function snap(i)
	local t = {}
	for k = 0, 1 do
		local o = 0x0112 + 16 * 16 + k * 4
		t[#t + 1] = string.format("%04X/%04X", rd(o), rd(o + 2))
	end
	say(string.format("[%02d] 0852=%d lift=%d sy=%04X dy=%04X dx=%04X | %s",
	                  i, rd(0x0852), rd(0x0910), rd(0x085E), rd(0x086A),
	                  rd(0x0866), table.concat(t, " ")))
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(150)   -- button edges are eaten for ~120 frames after a load
snap(0)
lib.press("B", 4)
for i = 1, 120 do
	emu.frameadvance()
	snap(i)
	if i % 6 == 0 then
		client.screenshot(string.format("%sshotb_%03d.png", lib.OUT, i))
	end
end
f:close()
console.log("fx66: done")
client.exit()
