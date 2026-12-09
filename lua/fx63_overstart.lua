-- fx63_overstart.lua: the FIRST frames of a real 1P game over.
--
-- fx62 waited before capturing and caught a state where 67 OBJ tiles
-- had already been replaced -- possibly the continue screen loading
-- over the crew rather than anything the lose animation does. This
-- catches the transition instead: it polls a frame at a time, and the
-- moment $0906 turns on it dumps VRAM and screenshots every frame,
-- dumping VRAM again at the end so the two can be diffed.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "overstart.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "level1.State")
lib.wait(60)

local guard = 0
while rd(0x0906) == 0 and guard < 4000 do
	if guard % 90 == 0 then
		wr(0x08D2, 1)
		joypad.set({ B = true }, 1)
	end
	emu.frameadvance()
	guard = guard + 1
end
say("0906 set at poll " .. guard)
lib.dump("VRAM", lib.OUT .. "over_t0_vram.bin")

for i = 1, 90 do
	say(string.format("[%02d] 0906=%04X aframe=%d bframe=%d hid=%d 920E=%04X",
	                  i, rd(0x0906), rd(0x0928), rd(0x0938), rd(0x0944),
	                  rd(0x920E)))
	if i <= 40 then
		client.screenshot(string.format("%sovs_%02d.png", lib.OUT, i))
	end
	if i <= 24 then
		lib.dump("VRAM", string.format("%sovv_%02d.bin", lib.OUT, i))
	end
	emu.frameadvance()
end
f:close()
console.log("fx63: done")
client.exit()
