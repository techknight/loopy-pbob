-- fx10_aimvar.lua: hunt the logical aim variable.
--
-- Records WRAM 0x0000-0x02FF every frame across: idle, hold-Right,
-- release, hold-Left, release, fire, flight. The logical aim variable
-- steps by a fixed amount per held frame and freezes the instant the
-- pad is released; the display angle ($BC) keeps easing afterwards.
-- Flight frames also capture the shot actor's position ramps.
-- Output: fx10b_trace.bin (frames x 0x300 bytes) + fx10b_phases.csv.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local bin = assert(io.open(lib.OUT .. "fx10b_trace.bin", "wb"))
local csv = assert(io.open(lib.OUT .. "fx10b_phases.csv", "w"))
csv:write("frame,phase\n")
local n = 0

local function run(frames, buttons, phase)
	for _ = 1, frames do
		if buttons then joypad.set(buttons, 1) end
		emu.frameadvance()
		n = n + 1
		bin:write(memory.read_bytes_as_binary_string(0, 0x2000, "WRAM"))
		csv:write(string.format("%d,%s\n", n, phase))
	end
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)

run(20, nil, "idle")
run(30, { Right = true }, "holdR")
run(30, nil, "relR")
run(50, { Left = true }, "holdL")
run(30, nil, "relL")
run(4, { B = true }, "fire")
run(90, nil, "flight")
client.screenshot(lib.OUT .. "fx10_land.png")
local g = assert(io.open(lib.OUT .. "fx10_grid.bin", "wb"))
g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
g:close()

bin:close()
csv:close()
console.log("fx10 done: " .. n .. " frames")
client.exit()
