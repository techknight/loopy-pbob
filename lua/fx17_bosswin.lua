-- fx17_bosswin.lua: hunt the boss win condition.
--
-- From post99.State (fresh fight), fire 24 shots cycling aim angles
-- (straight, slight left/right, wider), logging the bubble count and
-- ring cells before/after each and dumping a WRAM window per shot for
-- offline boss-HP hunting. Screenshots carry the score. If the fight
-- ends (win or fail), keep observing and capture whatever follows.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local COUNT = 0x08A2

local log = assert(io.open(lib.OUT .. "fx17.log", "w"))
local function say(s)
	log:write(s .. "\n")
	log:flush()
	console.log(s)
end

local function count() return memory.read_u16_le(COUNT, "WRAM") end

local function ring_cells()
	local n = 0
	for r = 0, 9 do
		for c = 0, 7 do
			local a = GRID + (r // 2) * 0x20 + (r % 2) * 0x10 + c * 2
			if memory.read_u8(a, "WRAM") == 12 then n = n + 1 end
		end
	end
	return n
end

local function dumpw(name)
	local f = assert(io.open(lib.OUT .. name, "wb"))
	f:write(memory.read_bytes_as_binary_string(0, 0x2000, "WRAM"))
	f:write(memory.read_bytes_as_binary_string(0x1D000, 0x800, "WRAM"))
	f:close()
end

savestate.load(lib.OUT .. "post99.State")
lib.wait(150)
dumpw("fx17_s00.bin")
say(string.format("start: count=%d rings=%d", count(), ring_cells()))

local aims = {
	{},                 -- straight
	{ Left = 8 },       -- slight left
	{ Right = 8 },      -- slight right
	{ Left = 20 },
	{ Right = 20 },
	{ Left = 14 },
}

for shot = 1, 24 do
	local aim = aims[(shot - 1) % #aims + 1]
	for dir, frames in pairs(aim) do
		lib.wait(frames, { [dir] = true })
	end
	lib.press("B", 4)
	lib.wait(160)
	dumpw(string.format("fx17_s%02d.bin", shot))
	client.screenshot(string.format("%sfx17_s%02d.png", lib.OUT, shot))
	say(string.format("shot %02d: count=%d rings=%d", shot, count(),
	                  ring_cells()))
	-- recentre-ish: mirror the aim back
	for dir, frames in pairs(aim) do
		local opp = (dir == "Left") and "Right" or "Left"
		lib.wait(frames, { [opp] = true })
	end
end

say("post-shots: observing 30 s")
for i = 1, 30 do
	lib.wait(60)
	if i % 5 == 0 then
		client.screenshot(string.format("%sfx17_e%02d.png", lib.OUT,
		                                i))
	end
end
client.screenshot(lib.OUT .. "fx17_end.png")
dumpw("fx17_end.bin")
savestate.save(lib.OUT .. "fx17_end.State")
say("fx17 done")
log:close()
client.exit()
