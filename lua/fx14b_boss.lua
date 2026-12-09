-- fx14_boss.lua: walk all 99 puzzle rounds with the round-skip trick and
-- capture the boss stage that follows (M7.5 recon).
--
-- Walker logic from rip_specials.lua. Savestates land at rounds 90 and
-- 99 plus the boss entry, so later sessions can jump straight there.
-- At the boss: a long observation capture (screenshots + WRAM dumps on
-- a cadence, no input), then a phase of firing shots to probe the
-- interaction rules.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local GRID_END = 0x1D340
local COUNT = 0x08A2

local log = assert(io.open(lib.OUT .. "fx14.log", "w"))
local function say(s)
	log:write(s .. "\n")
	log:flush()
	console.log(s)
end

local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end
local function count() return memory.read_u16_le(COUNT, "WRAM") end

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

local STATE = lib.OUT .. "walk.State"

local start_round = 1
local resume = io.open(lib.OUT .. "walk.round", "r")
if resume then
	start_round = tonumber(resume:read("*a")) or 1
	resume:close()
end
if start_round > 1 then
	savestate.load(lib.OUT .. "walk.State")
	say("resuming at round " .. start_round)
else
	savestate.load(lib.OUT .. "level1.State")
end
lib.wait(130)

for round = start_round, 99 do
	if not wait_playing_mash() then
		say("round " .. round .. ": never started playing; stopping")
		break
	end
	lib.wait(180)
	if round == 90 or round == 99 then
		savestate.save(lib.OUT .. "boss_r" .. round .. ".State")
		say("saved state at round " .. round)
	end
	savestate.save(STATE)
	local rf = assert(io.open(lib.OUT .. "walk.round", "w"))
	rf:write(tostring(round))
	rf:close()
	say("round " .. round .. " start")
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
		local ok, res = pcall(try_clear, STATE, colour)
		if not ok then
			say("round " .. round .. " colour " .. colour ..
			    " ERROR: " .. tostring(res))
		elseif res then
			cleared = true
			break
		else
			say("round " .. round .. " colour " .. colour ..
			    " no-clear")
		end
	end
	if not cleared then
		if round == 99 then
			say("round 99 clear undetected (expected: boss next)")
		else
			say("round " .. round .. ": clear failed; stopping")
			return client.exit()
		end
	end
	say("cleared round " .. round)
end

-- Whatever follows round 99: observe it.
say("post-99: observing")
savestate.save(lib.OUT .. "boss_entry.State")
for i = 1, 40 do
	lib.wait(60)
	client.screenshot(string.format("%sboss_o%02d.png", lib.OUT, i))
	if i % 5 == 0 then
		local f = assert(io.open(
			string.format("%sboss_w%02d.bin", lib.OUT, i), "wb"))
		f:write(memory.read_bytes_as_binary_string(0, 0x2000, "WRAM"))
		f:write(memory.read_bytes_as_binary_string(0x1D000, 0x1000,
		                                           "WRAM"))
		f:close()
	end
	-- mash start occasionally in case a card/prompt is waiting
	if i % 8 == 7 then lib.press("Start", 4) end
end
savestate.save(lib.OUT .. "boss_obs.State")

say("post-99: probing with shots")
for i = 1, 12 do
	lib.wait(30, (i % 3 == 0) and { Left = true }
	             or (i % 3 == 1) and { Right = true } or nil)
	lib.press("B", 4)
	lib.wait(90)
	client.screenshot(string.format("%sboss_p%02d.png", lib.OUT, i))
end
local f = assert(io.open(lib.OUT .. "boss_final_wram.bin", "wb"))
f:write(memory.read_bytes_as_binary_string(0, 0x20000, "WRAM"))
f:close()
client.screenshot(lib.OUT .. "boss_final.png")
say("fx14 done")
log:close()
client.exit()
