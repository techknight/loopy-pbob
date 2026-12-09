-- fx104_replay.lua: a plan from `./pbhost plan R` played on the original, with its
-- colours poked in, for a frame comparison with a REPLAY=1 build. PB_PLAN is the
-- plan, PB_TAG names the shots, PB_MORE is how many frames to run on past the plan.
-- Logs the field against the plan, each shot's aim, and every score and count step.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end
local tag = os.getenv("PB_TAG") or "replay"
local more = tonumber(os.getenv("PB_MORE") or "900")
local f = assert(io.open(lib.OUT .. "replay_" .. tag .. ".log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

-- PB_MODE=ch goes to CHALLENGE; PB_FIELD names a file for its dealt field, and the
-- run ends there, for the plan to start from. Emulation repeats, so the second run
-- deals the same. The plan's own `mode ch` holds the compress countdown.
local mode = os.getenv("PB_MODE") or "1p"
local round, cells, steps, shots, colours = 1, {}, {}, {}, {}
local hold = mode ~= "1p"
for line in (os.getenv("PB_PLAN") and io.lines(os.getenv("PB_PLAN")) or function() end) do
	local w = {}
	for x in string.gmatch(line, "%S+") do w[#w + 1] = x end
	if w[1] == "round" then round = tonumber(w[2])
	elseif w[1] == "cell" then cells[#cells + 1] = { tonumber(w[2]), tonumber(w[3]), tonumber(w[4]) }
	elseif w[1] == "step" then steps[#steps + 1] = { tonumber(w[2]), w[3] }
	elseif w[1] == "shot" then shots[#shots + 1] = tonumber(w[4])
	elseif w[1] == "colours" then for i = 2, #w do colours[i - 2] = tonumber(w[i]) end
	end
end

-- A wait that gives up: the run ends and the log says where, so a wrong turn in
-- the menus never leaves the emulator sitting there.
local function waitfor(cond, frames, what)
	for _ = 1, frames do
		if cond() then return end
		emu.frameadvance()
	end
	say("gave up waiting for " .. what)
	client.screenshot(lib.OUT .. "replay_" .. tag .. "_stuck.png")
	f:close()
	client.exit()
end

-- To the round: Start through the title, the menu and WHERE TO START. A new game sets
-- its round and loads the level with no frame between, so past round 1 the store
-- at 80:81CD..81D5 is patched out in the running image and the round is poked ahead of it.
if round > 1 then
	for i = 0, 8 do memory.writebyte(0x01CD + i, 0xEA, "CARTROM") end
end
lib.wait(300)
local tries = 0
if mode == "ch" then
	lib.wait(100)
	while rd(0x0520) == 0 and tries < 40 do
		lib.press("Start", 4)
		lib.wait(56)
		tries = tries + 1
	end
	for _ = 1, 2 do lib.press("Down", 4) lib.wait(16) end
	lib.press("Start", 4)
	waitfor(function() return rd(0x0A48) ~= 0 and rd(0x098C) > 0 end, 1800, "CHALLENGE")
elseif mode == "vs" then
	lib.wait(100)
	while rd(0x0520) == 0 and tries < 40 do
		lib.press("Start", 4)
		lib.wait(56)
		tries = tries + 1
	end
	lib.wait(30)
	lib.press("Down", 4)
	lib.wait(30)
	lib.press("Start", 4)
	lib.wait(150)
	lib.press("Down", 4)
	lib.wait(30)
	lib.press("Start", 4)
	lib.wait(150)
	lib.press("Start", 4)
	lib.wait(30)
	-- 2P is its own pad: the table's second argument, as fx54_vs2tally.lua has it.
	for _ = 1, 4 do
		joypad.set({ Start = true }, 2)
		emu.frameadvance()
	end
	lib.wait(2)
	waitfor(function() return rd(0x0824) ~= 0 and rd(0x098C) > 0 end, 1800, "the versus round")
end
while mode == "1p" and not (rd(0x0A6E) == 0 and rd(0x098C) > 0 and rd(0x0992) >= 1) and tries < 400 do
	for _ = 1, 34 do
		if round > 1 then
			wr(0x08CE, round)
			wr(0x08D0, round)
			wr(0x0992, round)
		end
		lib.wait(1, _ <= 4 and { Start = true } or nil)
		if rd(0x098C) > 0 and rd(0x0A6E) == 0 then break end
	end
	tries = tries + 1
end
say(string.format("in round: tries=%d 0992=%d", tries, rd(0x0992)))
local field = os.getenv("PB_FIELD")
if field then
	waitfor(function() return rd(0x098C) == 0 end, 1800, "the round card")
	local o = assert(io.open(field, "w"))
	for r = 0, 13 do
		for c = 0, 7 do
			local v = rd(0x1D200 + r * 16 + c * 2)
			if v ~= 0 and v < 0x100 then o:write(string.format("cell %d %d %d\n", r, c, v)) end
			v = rd(0x1D300 + r * 16 + c * 2)
			if mode == "vs" and v ~= 0 and v < 0x100 then
				o:write(string.format("cell2 %d %d %d\n", r, c, v))
			end
		end
	end
	o:close()
	f:close()
	client.exit()
end
wr(0x0862, colours[0])
wr(0x086E, colours[1])
if hold then wr(0x08D2, 5) end
if mode == "vs" then
	wr(0x0864, 1)
	wr(0x0870, 1)
	wr(0x08D4, 5)
end

if hold then
	while rd(0x098C) > 0 do
		wr(0x08D2, 5)
		if mode == "vs" then wr(0x08D4, 5) end
		emu.frameadvance()
	end
end
local bad = 0
for _, c in ipairs(cells) do
	local v = rd(0x1D200 + c[1] * 16 + c[2] * 2)
	if v ~= c[3] then
		bad = bad + 1
		say(string.format("field r%d c%d plan %d rom %d", c[1], c[2], c[3], v))
	end
end
say(string.format("field: %d planned cells, %d differ", #cells, bad))

waitfor(function() return rd(0x098C) == 0 end, 1800, "the round card")
-- The two free counters, set the same in the port (ReplayPad).
wr(0x081C, 0)
wr(0x0332, 0x1234)

local n, nextc, shot, lastst, laststep = 0, 2, 0, rd(0x0852), ""
if mode == "vs" then
	local t = {}
	for c = 0, 31 do t[#t + 1] = string.format("%04X", rd(0x1B800 + c * 2)) end
	say("hud map " .. table.concat(t, " "))
end
local function tick(pad)
	lib.wait(1, pad ~= "None" and { [pad] = true } or nil)
	if hold then wr(0x08D2, 5) end
	if mode == "vs" then
		wr(0x08D4, 5)
		-- 2P's on-deck ball stays colour 1.
		wr(0x0870, 1)
	end
	client.screenshot(lib.OUT .. string.format("dense/%s_%05d.png", tag, n))
	n = n + 1
	local st = rd(0x0852)
	if st == 16 and lastst ~= 16 and colours[nextc] then
		wr(0x086E, colours[nextc])
		nextc = nextc + 1
	end
	if st ~= 0 and lastst == 0 then
		shot = shot + 1
		say(string.format("f%05d shot %d aim %d plan %s ld %d", n, shot, rd(0x08BA) - 0x40,
			tostring(shots[shot]), rd(0x0862)))
	end
	if pad == "B" or st ~= lastst then say(string.format("f%05d st %d pad %s", n, st, pad)) end
	if st == 9 and lastst ~= 9 then
		local t = {}
		for r = 0, 14 do
			local row = {}
			for c = 0, 7 do row[#row + 1] = string.format("%04X", rd(0x1D200 + r * 16 + c * 2)) end
			t[#t + 1] = table.concat(row, " ")
		end
		say("grid " .. table.concat(t, " / "))
		say(string.format("phase 0856=%d", rd(0x0856)))
	end
	lastst = st
	local s = string.format("count %d score %04X%04X", rd(0x08A2), rd(0x0958), rd(0x0954))
	if s ~= laststep then
		say(string.format("f%05d %s st %d", n, s, st))
		laststep = s
	end
end
-- A lag frame is one the game did not finish: versus has them on the original and
-- the port's plan does not, so the script waits it out with the pad as it was.
for _, s in ipairs(steps) do
	for _ = 1, s[1] do
		tick(s[2])
		while emu.islagged() do tick(s[2]) end
	end
end
say(string.format("plan done at f%05d", n))
for _ = 1, more do tick("None") end
f:close()
client.exit()
