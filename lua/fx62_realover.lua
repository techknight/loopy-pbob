-- fx62_realover.lua: an HONEST 1P game over, and what the crew does in it.
--
-- Everything so far has poked sub_00EA96's eleven words to get the lose
-- animation. This loses for real instead: $7E08D2 is shots-until-
-- compress, so poking it to 1 before each shot drops the ceiling every
-- time and the field crosses the deadline in a couple of dozen shots.
-- Then it logs the crew channels and $0906 frame by frame.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "realover.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

savestate.load(lib.OUT .. "level1.State")
lib.wait(60)

local shots = 0
while shots < 40 and rd(0x0906) == 0 do
	wr(0x08D2, 1)
	lib.press("B", 4)
	lib.wait(70)
	shots = shots + 1
	say(string.format("shot %d: 0906=%04X 1FFB=%04X 920E=%04X count=%d",
	                  shots, rd(0x0906), rd(0x1FFB), rd(0x920E), rd(0x08A2)))
end
say("stopped after " .. shots .. " shots, 0906=" .. string.format("%04X", rd(0x0906)))

lib.dump("VRAM", lib.OUT .. "realover_vram.bin")

for i = 1, 48 do
	emu.frameadvance()
	say(string.format("[%02d] 0906=%04X aframe=%d bframe=%d hid=%d 08FE=%04X 0824=%04X 0822=%04X",
	                  i, rd(0x0906), rd(0x0928), rd(0x0938), rd(0x0944),
	                  rd(0x08FE), rd(0x0824), rd(0x0822)))
	for _, g in ipairs({ 17, 18, 19, 20 }) do
		local t = {}
		for k = 0, 3 do
			local o = 0x0112 + g * 16 + k * 4
			t[#t + 1] = string.format("%04X/%04X", rd(o), rd(o + 2))
		end
		say(string.format("   g%02d %s", g, table.concat(t, " ")))
	end
	client.screenshot(string.format("%srealover_%02d.png", lib.OUT, i))
end
f:close()
client.exit()
