-- fx78_walk51.lua: walk the original from walk19.State to round 51 (the
-- first of theme 13's, rounds 51-57) with fx19's round-skip trick and
-- save walk51.State there, for fx76_bdscroll.lua. Discovery tooling.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local sigs = dofile("G:/LoopyPbob/loopy-pbob/lua/level_sigs.lua")

local GRID = 0x1D200
local COUNT = 0x08A2

local log = assert(io.open(lib.OUT .. "walk51.log", "w"))
local function say(s) log:write(s .. "\n") log:flush() console.log(s) end

local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end
local function count() return memory.read_u16_le(COUNT, "WRAM") end

local function wait_playing_mash()
	local g = 0
	while not playing() and g < 6000 do
		emu.frameadvance()
		g = g + 1
		if g % 300 == 299 then lib.press("Start", 4) end
	end
	return playing()
end

local function identify()
	local live = {}
	for c = 0, 7 do
		live[#live + 1] = memory.read_u8(GRID + c * 2, "WRAM")
	end
	for c = 0, 6 do
		live[#live + 1] = memory.read_u8(GRID + 0x10 + c * 2, "WRAM")
	end
	for idx, sig in ipairs(sigs) do
		local ok = true
		for i = 1, 15 do
			if sig[i] ~= 255 and sig[i] ~= live[i] then
				ok = false
				break
			end
		end
		if ok then return idx end
	end
	return nil
end

local function try_clear(state, colour)
	savestate.load(state)
	lib.wait(120)
	for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
	memory.write_u8(GRID + 6, colour, "WRAM")
	memory.write_u8(GRID + 8, colour, "WRAM")
	memory.write_u16_le(COUNT, 2, "WRAM")
	memory.write_u8(0x08D2, 9, "WRAM")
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

local STATE = lib.OUT .. "walk_tmp.State"

savestate.load(lib.OUT .. "walk19.State")
lib.wait(130)

for guard = 1, 60 do
	if not wait_playing_mash() then
		say("stopped: never playing")
		break
	end
	lib.wait(200)
	local round = identify()
	if not round then
		say("unidentified; stopping")
		break
	end
	say(string.format("round %d 08D6=%d", round, memory.read_u16_le(0x08D6, "WRAM")))
	if round == 51 then
		savestate.save(lib.OUT .. "walk51.State")
		client.screenshot(lib.OUT .. "walk51.png")
		say("saved walk51.State")
		break
	end
	savestate.save(STATE)
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
		if try_clear(STATE, colour) then cleared = true break end
	end
	if not cleared then
		say("round " .. round .. " clear failed; stopping")
		break
	end
end
say("fx78 done")
log:close()
client.exit()
