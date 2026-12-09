-- fx47_vsart.lua: dump VRAM while the round-end banners are up, so the
-- OBJ tiles sub_00F814's records name can be matched against the ROM
-- stream they came from.
--
-- Snes9x core. Writes lua/out/vsend_vram.bin + vsend_shot.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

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

local shots = 0
while rd(0x0994) == 0 and shots < 400 do
	lib.press("B", 4)
	lib.wait(20)
	shots = shots + 1
end
-- Past the fade and the pause, into the banner hold.
lib.wait(200)
console.log(string.format("banner at f=%d x1=%04X y1=%04X", emu.framecount(),
                          rd(0x09F0), rd(0x09F4)))
client.screenshot(lib.OUT .. "vsend_shot.png")
lib.dump("VRAM", lib.OUT .. "vsend_vram.bin")
client.exit()
