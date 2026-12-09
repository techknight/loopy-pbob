-- rip_round2.lua: reach round 2 without knowing the physics, by editing the
-- live grid ($7ED200) into a one-shot win, then capture round 2 gameplay.
--
-- Works on either ROM (state-driven navigation via $7E920E / $7E1FFB).
-- Set PB_TAG=us / PB_TAG=jp to name the outputs.
--
-- Method: zero the whole play grid; if the engine doesn't auto-clear, place
-- a same-colour pair at the top centre and fire straight up -- when the
-- fired colour matches, the trio pops, the field is empty, round clear.
-- The loaded bubble's colour is unknown, so try each colour in turn from a
-- savestate until one round-clears.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local TAG = os.getenv("PB_TAG") or "us"

local GRID = 0x1D200
local GRID_END = 0x1D340 -- through row ~9; sentinels above are untouched

local function in_game() return memory.read_u8(0x920E, "WRAM") == 1 end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end

-- Boot -> 1P gameplay.
local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end
assert(in_game(), "never reached the 1P game")
while not playing() do emu.frameadvance() end
lib.wait(130) -- ROUND-card wipe fully done (it eats fire edges)

local STATE = lib.OUT .. "inplay_" .. TAG .. ".State"
savestate.save(STATE)
console.log("in play; state saved, frame " .. emu.framecount())

local function zero_grid()
	for a = GRID, GRID_END - 1 do
		memory.write_u8(a, 0, "WRAM")
	end
end

-- Level 2's top row is [. 3 3 3 2 2 2 .] in BOTH regions -- use it as the
-- unambiguous "round 2 has loaded" signature. ($7E1FFB alone proved too
-- loose: it also drops during hurry-up moments.)
local function round2_loaded()
	return memory.read_u8(GRID + 2, "WRAM") == 3
	   and memory.read_u8(GRID + 4, "WRAM") == 3
	   and memory.read_u8(GRID + 6, "WRAM") == 3
	   and memory.read_u8(GRID + 8, "WRAM") == 2
	   and memory.read_u8(GRID + 10, "WRAM") == 2
	   and memory.read_u8(GRID + 12, "WRAM") == 2
end

-- One attempt: empty the field down to a same-colour pair, fix the bubble
-- counter ($7E08A2) to match, fire straight up. If the loaded bubble's
-- colour matches the pair, the trio pops, count hits 0, round clears.
local function try_clear(colour)
	savestate.load(STATE)
	lib.wait(10)
	zero_grid()
	-- Row 0, columns 3 and 4 (2 bytes per cell).
	memory.write_u8(GRID + 3 * 2, colour, "WRAM")
	memory.write_u8(GRID + 4 * 2, colour, "WRAM")
	memory.write_u16_le(0x08A2, 2, "WRAM")
	lib.press("B", 4) -- fire straight up
	for _ = 1, 1200 do
		emu.frameadvance()
		if round2_loaded() then return true end
	end
	return false
end

local cleared = false
for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
	if try_clear(colour) then
		console.log("cleared with colour " .. colour)
		cleared = true
		break
	end
	console.log("no clear with colour " .. colour)
end
assert(cleared, "could not engineer a round clear")

-- Round 2 is loaded; ride into active play.
local guard = 0
while not playing() and guard < 3000 do
	emu.frameadvance()
	guard = guard + 1
end
assert(playing(), "round 2 never started")
-- The ROUND card lingers well past the playing flag and covers the middle
-- rows -- exactly where the US/JP layouts differ -- so wait it out fully.
lib.wait(350)

client.screenshot(lib.OUT .. "round2_" .. TAG .. ".png")
lib.dump("WRAM", lib.OUT .. "round2_" .. TAG .. "_wram.bin")
console.log("round 2 captured, frame " .. emu.framecount())
client.exit()
