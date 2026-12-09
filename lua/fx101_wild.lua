-- fx101_wild.lua: the JP original's wild ball in CHALLENGE. The per-colour table
-- $0A4A.. is poked to $2F, so the next pop or drop reaches 48 through the ROM's
-- own 85:E93E arm, and the ball is then fired and logged a frame at a time. A
-- poke test of one code path, to confirm a reading.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local f = assert(io.open(lib.OUT .. "wild.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function census()
	local t = {}
	for i = 0, 0xDE, 2 do
		local v = rd(0x1D200 + i)
		if v ~= 0 then t[v] = (t[v] or 0) + 1 end
	end
	local s = ""
	for k = 1, 12 do
		if t[k] then s = s .. string.format(" %d:%d", k, t[k]) end
	end
	return s
end

local function line(n)
	return string.format("%3d st=%2d ld=%2d nx=%2d 087E=%03X 0892=%03X 0896=%02X 089A=%03X "
		.. "0972=%04X 08A2=%2d 08EA=%3d 08D2=%2d 5E=%04X score=%04X%04X |%s",
		n, rd(0x0852), rd(0x0862), rd(0x086E), rd(0x087E), rd(0x0892), rd(0x0896), rd(0x089A),
		rd(0x0972), rd(0x08A2), rd(0x08EA), rd(0x08D2), rd(0x0A5E), rd(0x0958), rd(0x0954), census())
end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
for _ = 1, 2 do lib.press("Down", 4) lib.wait(16) end
lib.press("Start", 4)
guard = 0
while not (rd(0x0A48) ~= 0 and rd(0x098C) > 0) and guard < 1200 do
	emu.frameadvance()
	guard = guard + 1
end
if rd(0x0A48) == 0 then
	say("not in CHALLENGE")
	f:close()
	client.exit()
end
while rd(0x098C) > 0 or rd(0x0AEC) > 0 do emu.frameadvance() end
say(string.format("in play 0A48=%d 08D2=%d", rd(0x0A48), rd(0x08D2)))

for i = 0, 7 do memory.write_u16_le(0x0A4A + i * 2, 0x2F, "WRAM") end

-- Fire until the arm is taken, moving the aim so a pop comes soon.
local shots = 0
local pad = { "Left", "Right" }
while rd(0x0A5E) == 0 and rd(0x086E) ~= 12 and rd(0x0862) ~= 12 and shots < 30 do
	while rd(0x0852) ~= 0 do
		emu.frameadvance()
		if rd(0x0A5E) ~= 0 then break end
	end
	if rd(0x0A5E) ~= 0 then break end
	lib.wait(6 + shots % 5 * 4, { [pad[shots % 2 + 1]] = true })
	lib.press("B", 2)
	shots = shots + 1
	-- Keep the other colours one short: a pop may have reset the table.
	for n = 1, 90 do
		emu.frameadvance()
		if rd(0x0A5E) ~= 0 then break end
		if rd(0x0852) == 0 then break end
	end
end
say(string.format("arm after %d shots: %s", shots, line(0)))
if rd(0x0A5E) == 0 then
	say("the arm was not taken; poking $0A5E")
	memory.write_u16_le(0x0A5E, 0xFFFF, "WRAM")
end

-- Run to the ball on deck, then in the slot.
while rd(0x086E) ~= 12 do emu.frameadvance() end
say("on deck: " .. line(0))
while rd(0x0852) ~= 0 do emu.frameadvance() end
lib.wait(4)
client.screenshot(lib.OUT .. "wild_ondeck.png")
if rd(0x0862) ~= 12 then
	lib.wait(12, { Left = true })
	lib.press("B", 2)
	while rd(0x0862) ~= 12 do emu.frameadvance() end
end
while rd(0x0852) ~= 0 do emu.frameadvance() end
lib.wait(4)
say("loaded: " .. line(0))
client.screenshot(lib.OUT .. "wild_loaded.png")

local before = census()
say("before:" .. before)
lib.press("B", 2)
local last = -1
local shot = 0
for n = 1, 260 do
	emu.frameadvance()
	local st = rd(0x0852)
	-- Every frame from the landing on; the flight only when the state moves.
	if st ~= 1 and st ~= 2 or st ~= last then say(line(n)) end
	if st ~= 0 and st >= 3 and n % 3 == 0 and shot < 30 then
		shot = shot + 1
		client.screenshot(lib.OUT .. string.format("wild_%03d.png", n))
	elseif st == 1 and shot == 0 and n % 12 == 0 then
		client.screenshot(lib.OUT .. string.format("wild_flight_%03d.png", n))
	end
	last = st
	if st == 0 and n > 40 then break end
end
say("after:" .. census())
f:close()
client.exit()
