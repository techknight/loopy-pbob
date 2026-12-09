-- rip_levels.lua: walk every 1P round, dumping the live grid at the start
-- of each -- ground truth for verifying the decoded ROM level table.
--
-- Per round: dump the grid region + screenshot, then engineer a clear by
-- emptying the field to a same-colour pair (bubble counter $7E08A2 fixed to
-- 2) and firing straight up, iterating pair colours from a savestate until
-- the loaded bubble matches. Success = the counter reloading above 3 (a
-- fresh level); a stable 3 = wrong colour, fail fast to the next.
--
-- PB_TAG names outputs; PB_ROUNDS caps the walk (default 99).
-- Run: scripts/run-bizhawk.ps1 -Lua lua\rip_levels.lua

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local TAG = os.getenv("PB_TAG") or "us"
local ROUNDS = tonumber(os.getenv("PB_ROUNDS") or "99")

local GRID = 0x1D200
local GRID_END = 0x1D340
local COUNT = 0x08A2

local function in_game() return memory.read_u8(0x920E, "WRAM") == 1 end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end
local function count() return memory.read_u16_le(COUNT, "WRAM") end

local log = assert(io.open(lib.OUT .. "rip_levels_" .. TAG .. ".log", "w"))
local function say(s)
	log:write(s .. "\n")
	log:flush()
	console.log(s)
end

-- Boot into round 1.
local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end
assert(in_game(), "never reached the 1P game")

local function wait_playing_mash()
	-- Ride cards/intermissions into active play, tapping Start now and
	-- then to skip any interlude that wants a button (never during play).
	local guard = 0
	while not playing() and guard < 6000 do
		emu.frameadvance()
		guard = guard + 1
		if guard % 300 == 299 then lib.press("Start", 4) end
	end
	return playing()
end

local function dump_grid(round)
	local f = assert(io.open(string.format("%sgrid_%s_r%02d.bin", lib.OUT,
	                                       TAG, round), "wb"))
	f:write(memory.read_bytes_as_binary_string(0x1D1C0, GRID_END - 0x1D1C0,
	                                           "WRAM"))
	f:close()
end

local function zero_grid()
	for a = GRID, GRID_END - 1 do
		memory.write_u8(a, 0, "WRAM")
	end
end

-- One clear attempt; true once a fresh level's counter appears.
local function try_clear(state, colour)
	savestate.load(state)
	-- A fire press lands only ~120 frames after a savestate load; earlier
	-- edges are eaten (the same input-blocking window as the ROUND-card
	-- wipe). 10 frames looked fine and silently never fired.
	lib.wait(120)
	zero_grid()
	memory.write_u8(GRID + 6, colour, "WRAM")
	memory.write_u8(GRID + 8, colour, "WRAM")
	memory.write_u16_le(COUNT, 2, "WRAM")
	lib.press("B", 4)
	-- Phase 1: did the shot pop (count -> 0) or stick (stable 3)?
	local popped = false
	local stable3 = 0
	for _ = 1, 600 do
		emu.frameadvance()
		local c = count()
		if c == 0 then
			popped = true
			break
		end
		if c > 3 then return true end -- next level already in
		if c == 3 then
			-- A match still reads 3 through the pop animation, which
			-- runs well past a second; only a LONG stable 3 means the
			-- shot truly stuck (wrong colour).
			stable3 = stable3 + 1
			if stable3 > 300 then return false end
		else
			stable3 = 0
		end
	end
	if not popped then return false end
	-- Phase 2: ride the win fanfare + ROUND card until the next level's
	-- counter appears. This is long (15 s+), which is exactly what the
	-- first version of this loop under-waited for.
	for _ = 1, 3000 do
		emu.frameadvance()
		if count() > 3 then return true end
	end
	return false
end

local STATE = lib.OUT .. "walk_" .. TAG .. ".State"

for round = 1, ROUNDS do
	if not wait_playing_mash() then
		say(string.format("round %d: never reached play; stopping", round))
		break
	end
	lib.wait(130) -- card wipe fully done
	dump_grid(round)
	client.screenshot(string.format("%sround_%s_r%02d.png", lib.OUT, TAG,
	                                round))
	say(string.format("round %d: grid dumped (count=%d)", round, count()))
	if round == ROUNDS then break end

	savestate.save(STATE)
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8, 9, 10, 11, 12 }) do
		if try_clear(STATE, colour) then
			say(string.format("round %d: cleared with colour %d",
			                  round, colour))
			cleared = true
			break
		end
	end
	if not cleared then
		say(string.format("round %d: NO COLOUR CLEARED; stopping", round))
		break
	end
end

say("rip_levels: done at frame " .. emu.framecount())
log:close()
client.exit()
