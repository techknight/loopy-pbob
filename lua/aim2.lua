local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local f = assert(io.open(lib.OUT .. "aim2.csv", "w"))
f:write("frame,phase,bc,y,x\n")
local n = 0
local function run(frames, buttons, phase)
	for _ = 1, frames do
		if buttons then joypad.set(buttons, 1) end
		emu.frameadvance()
		n = n + 1
		f:write(string.format("%d,%s,%d,%d,%d\n", n, phase,
			memory.read_u16_le(0xBC, "WRAM"),
			memory.read_u16_le(0x212, "WRAM"),
			memory.read_u16_le(0x214, "WRAM")))
	end
end
savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
run(40, { Right = true }, "dpadR")
run(10, nil, "idle")
run(4, { B = true }, "fire")
run(50, nil, "flight")
f:close()
client.screenshot(lib.OUT .. "aim2.png")
client.exit()
