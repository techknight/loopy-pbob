-- fx64_overarc.lua: the whole 1P game-over sequence, start to finish.
--
-- fx63 found the crew's 32 OBJ tiles (0x70-0x8F, and 67 OBJ tiles in
-- all) replaced on the THIRD frame after $0906 turns on. This watches
-- long enough to tell whether that is a deliberate game-over look that
-- holds, or the next screen's art landing early in a transition.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "overarc.log", "w"))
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

for i = 1, 400 do
	if i % 10 == 0 then
		f:write(string.format("[%03d] 0906=%04X aframe=%d bframe=%d\n",
		                      i, rd(0x0906), rd(0x0928), rd(0x0938)))
		f:flush()
		client.screenshot(string.format("%sarc_%03d.png", lib.OUT, i))
	end
	emu.frameadvance()
end
f:close()
console.log("fx64: done")
client.exit()
