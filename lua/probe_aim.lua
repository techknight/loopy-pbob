-- probe_aim.lua: watch the aim-angle state while holding L and R, then fire
-- and log the projectile position, to pin the aim variable and the
-- aim->velocity relation.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "aim_watch.csv", "w"))
f:write("frame,phase,b8,ba,bc,y212,x214\n")

local function row(n, phase)
	f:write(string.format("%d,%s,%d,%d,%d,%d,%d\n", n, phase,
		memory.read_u16_le(0xB8, "WRAM"),
		memory.read_u16_le(0xBA, "WRAM"),
		memory.read_u16_le(0xBC, "WRAM"),
		memory.read_u16_le(0x212, "WRAM"),
		memory.read_u16_le(0x214, "WRAM")))
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)

local n = 0
local function run(frames, buttons, phase)
	for _ = 1, frames do
		if buttons then joypad.set(buttons, 1) end
		emu.frameadvance()
		n = n + 1
		row(n, phase)
	end
end

run(10, nil, "idle")
run(30, { R = true }, "holdR")
run(10, nil, "idle2")
run(30, { L = true }, "holdL")
run(10, nil, "idle3")
run(4, { B = true }, "fire")
run(40, nil, "flight")

f:close()
client.screenshot(lib.OUT .. "aim_watch.png")
client.exit()
