-- fx15_roundvar.lua: find the round-number WRAM variable. Dump a WRAM
-- window at round 1 in-play, clear it with the round-skip trick, dump
-- again at round 2, clear, dump at round 3. A byte stepping 0,1,2 (or
-- 1,2,3) across the dumps is the counter.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local COUNT = 0x08A2

local function dumpw(name)
	local f = assert(io.open(lib.OUT .. name, "wb"))
	f:write(memory.read_bytes_as_binary_string(0, 0x2000, "WRAM"))
	f:write(memory.read_bytes_as_binary_string(0x1C000, 0x2000, "WRAM"))
	f:close()
end

local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end

local function clear_round()
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
		local st = lib.OUT .. "fx15.State"
		savestate.save(st)
		for a = GRID, GRID + 0x140 - 1 do
			memory.write_u8(a, 0, "WRAM")
		end
		memory.write_u8(GRID + 6, colour, "WRAM")
		memory.write_u8(GRID + 8, colour, "WRAM")
		memory.write_u16_le(COUNT, 2, "WRAM")
		memory.write_u8(0x08D2, 9, "WRAM")
		lib.press("B", 4)
		local ok = false
		for _ = 1, 900 do
			emu.frameadvance()
			if memory.read_u16_le(COUNT, "WRAM") > 3 then
				ok = true
				break
			end
		end
		if ok then return true end
		savestate.load(st)
		lib.wait(120)
	end
	return false
end

local function wait_play()
	local g = 0
	while not playing() and g < 3000 do
		emu.frameadvance()
		g = g + 1
	end
	lib.wait(200)
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
dumpw("fx15_r1.bin")
clear_round()
wait_play()
dumpw("fx15_r2.bin")
clear_round()
wait_play()
dumpw("fx15_r3.bin")
console.log("fx15 done")
client.exit()
