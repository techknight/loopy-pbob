-- fx38_maskwatch.lua: log the reachable-colour mask $08AE alongside the
-- compress counter $08D2 and the grid, at the start of each round, so the
-- port's flood fill (sub_00D71F/sub_00D778) can be checked cell for cell. Uses the poke-clear trick to advance.
--
-- PB_ROUNDS caps the walk (default 24). Snes9x core.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local ROUNDS = tonumber(os.getenv("PB_ROUNDS") or "30")

local GRID = 0x1D200
local GRID_END = 0x1D340
local COUNT = 0x08A2

local function in_game() return memory.read_u8(0x920E, "WRAM") == 1 end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end
local function count() return memory.read_u16_le(COUNT, "WRAM") end

local f = assert(io.open(lib.OUT .. "maskwatch.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end
assert(in_game(), "never reached the 1P game")

local function wait_playing_mash()
	local guard = 0
	while not playing() and guard < 6000 do
		emu.frameadvance()
		guard = guard + 1
		if guard % 300 == 299 then lib.press("Start", 4) end
	end
	return playing()
end

local function zero_grid()
	for a = GRID, GRID_END - 1 do memory.write_u8(a, 0, "WRAM") end
end

local function try_clear(state, colour)
	savestate.load(state)
	lib.wait(120)
	zero_grid()
	memory.write_u8(GRID + 6, colour, "WRAM")
	memory.write_u8(GRID + 8, colour, "WRAM")
	memory.write_u16_le(COUNT, 2, "WRAM")
	lib.press("B", 4)
	local popped = false
	local stable3 = 0
	for _ = 1, 600 do
		emu.frameadvance()
		local c = count()
		if c == 0 then popped = true break end
		if c > 3 then return true end
		if c == 3 then
			stable3 = stable3 + 1
			if stable3 > 300 then return false end
		else
			stable3 = 0
		end
	end
	if not popped then return false end
	for _ = 1, 3000 do
		emu.frameadvance()
		if count() > 3 then return true end
	end
	return false
end

local STATE = lib.OUT .. "cad.State"

for round = 1, ROUNDS do
	if not wait_playing_mash() then
		say(string.format("round %d: never reached play", round))
		break
	end
	lib.wait(130)
	do
		local g = {}
		for r = 0, 15 do
			local row = ""
			for c = 0, 7 do
				row = row .. string.format("%02X",
					memory.read_u16_le(GRID + r * 0x10 + c * 2,
						"WRAM"))
			end
			g[#g + 1] = row
		end
		say(string.format("round %d: 08D2=%d 08AE=%04X 08B2=%d grid=%s",
			round, memory.read_u8(0x08D2, "WRAM"),
			memory.read_u16_le(0x08AE, "WRAM"),
			memory.read_u16_le(0x08B2, "WRAM"),
			table.concat(g, ",")))
	end
	if round == ROUNDS then break end
	savestate.save(STATE)
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8, 9, 10, 11, 12 }) do
		if try_clear(STATE, colour) then
			cleared = true
			break
		end
	end
	if not cleared then
		say(string.format("round %d: NO CLEAR; stopping", round))
		break
	end
end
say("done")
f:close()
client.exit()
