-- fx16_boss.lua: finish the walk to the boss with ground truth.
--
-- fx14's walker counted rounds itself and drifted (it "finished 99"
-- while the game sat at round 90). This one identifies the LOADED LEVEL
-- each round from its live-grid signature (lua/level_sigs.lua,
-- rows 0-1 with randomiser wildcards, collision-free across all 99),
-- so the counter cannot drift. After the real round 99 clears, the
-- post-round-99 content is captured WITHOUT any Start presses (fx14's
-- observation mash just paused the game).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local sigs = dofile("G:/LoopyPbob/loopy-pbob/lua/level_sigs.lua")

local GRID = 0x1D200
local COUNT = 0x08A2

local log = assert(io.open(lib.OUT .. "fx16.log", "w"))
local function say(s)
	log:write(s .. "\n")
	log:flush()
	console.log(s)
end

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
		if ok then return idx end -- 1-based round number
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

local STATE = lib.OUT .. "walk16.State"

savestate.load(lib.OUT .. "boss_entry.State")
lib.wait(130)

for guard = 1, 30 do
	if not wait_playing_mash() then
		say("iteration " .. guard .. ": never reached playing; stop")
		break
	end
	lib.wait(200)
	local round = identify()
	say("in play; identified round " ..
	    (round and tostring(round) or "UNKNOWN"))
	if not round then
		client.screenshot(lib.OUT .. "fx16_unknown.png")
		lib.dump("WRAM", lib.OUT .. "fx16_unknown_wram.bin")
		say("unidentified layout -- possible boss; observing")
		break
	end
	savestate.save(STATE)
	if round == 99 then
		savestate.save(lib.OUT .. "round99.State")
		say("round 99: saved state; clearing it now")
	end
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
		if try_clear(STATE, colour) then cleared = true break end
	end
	if not cleared then
		say("round " .. round .. ": could not clear; stop")
		return client.exit()
	end
	say("cleared round " .. round)
	if round == 99 then
		say("post-99 reached")
		break
	end
end

-- Observe whatever follows -- NO input at all.
savestate.save(lib.OUT .. "post99.State")
for i = 1, 45 do
	lib.wait(60)
	client.screenshot(string.format("%spost99_o%02d.png", lib.OUT, i))
	if i % 5 == 0 then
		local f = assert(io.open(
			string.format("%spost99_w%02d.bin", lib.OUT, i), "wb"))
		f:write(memory.read_bytes_as_binary_string(0, 0x2000, "WRAM"))
		f:write(memory.read_bytes_as_binary_string(0x1D000, 0x1000,
		                                           "WRAM"))
		f:close()
	end
	if i == 10 or i == 40 then
		lib.dump("VRAM", string.format("%spost99_vram%02d.bin",
		                               lib.OUT, i))
	end
end
savestate.save(lib.OUT .. "post99_obs.State")

-- Then probe: a few shots, spaced out.
say("probing with shots")
for i = 1, 10 do
	lib.wait(30, (i % 3 == 0) and { Left = true }
	             or (i % 3 == 1) and { Right = true } or nil)
	lib.press("B", 4)
	lib.wait(120)
	client.screenshot(string.format("%spost99_p%02d.png", lib.OUT, i))
end
lib.dump("WRAM", lib.OUT .. "post99_final_wram.bin")
lib.dump("VRAM", lib.OUT .. "post99_final_vram.bin")
client.screenshot(lib.OUT .. "post99_final.png")
say("fx16 done")
log:close()
client.exit()
