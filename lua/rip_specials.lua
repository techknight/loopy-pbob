-- rip_specials.lua: walk to the rounds containing the special bubble types
-- (codes 9/10/11) and capture card-free screenshots for identification.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local WANT = { [3] = true, [5] = true, [8] = true, [19] = true }
local LAST = 19

local GRID = 0x1D200
local GRID_END = 0x1D340
local COUNT = 0x08A2

local function in_game() return memory.read_u8(0x920E, "WRAM") == 1 end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end
local function count() return memory.read_u16_le(COUNT, "WRAM") end

local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end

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

local STATE = lib.OUT .. "spec.State"

for round = 1, LAST do
	if not wait_playing_mash() then break end
	lib.wait(400) -- card fully gone
	if WANT[round] then
		client.screenshot(string.format("%sspecial_r%02d.png", lib.OUT,
		                                round))
	end
	if round == LAST then break end
	savestate.save(STATE)
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8, 9, 10, 11, 12 }) do
		if try_clear(STATE, colour) then cleared = true break end
	end
	if not cleared then break end
end
console.log("rip_specials: done")
client.exit()
