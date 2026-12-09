-- fx94_vs2end.lua: what END on the two-human tally does on the original.
-- docs/vs.md used to say it goes back to the mode menu; the code at
-- 8F:E7F8..E7FD -> loc_0FE846 says the record, sound $24 and RESULTS. Plays a
-- match with neither pad touched as fx54_vs2tally.lua does, moves the tally's
-- capsule to END, confirms, and logs the record words and the sound commands,
-- with shots of whatever follows. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function rd8(a) return memory.read_u8(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vs2end.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local frame, last_w = 0, rd8(0x04F6)
local function poll()
	local w = rd8(0x04F6)
	while last_w ~= w do
		local slot, id = rd8(0x050A + last_w), rd8(0x0512 + last_w)
		if slot == 0 then say(string.format("f%06d MUSIC %02X", frame, id)) end
		last_w = (last_w + 1) % 8
	end
end
local rec = ""
local function poll_rec()
	local s = string.format("2p=%X/%X/%X new=%X session=%X/%X/%X 0824=%d",
	    rd(0x0B52), rd(0x0B54), rd(0x0B56), rd(0x0B5E),
	    rd(0x0960), rd(0x0962), rd(0x096C), rd(0x0824))
	if s ~= rec then
		say(string.format("f%06d record %s", frame, s))
		rec = s
	end
end
local function step(buttons, pad)
	if buttons then joypad.set(buttons, pad or 1) end
	emu.frameadvance()
	frame = frame + 1
	poll()
	poll_rec()
end
local function hold(btn, n, pad)
	for _ = 1, n do step({ [btn] = true }, pad) end
	for _ = 1, 2 do step() end
end
local function idle(n)
	for _ = 1, n do step() end
end

client.speedmode(800)
idle(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	hold("Start", 4)
	idle(56)
	guard = guard + 1
end
idle(30)
hold("Down", 4)
idle(30)
hold("Start", 4)
idle(150)
hold("Down", 4)
idle(30)
hold("Start", 4)
idle(150)
hold("Start", 4)
idle(30)
hold("Right", 4, 2)
idle(20)
hold("Right", 4, 2)
idle(20)
hold("Start", 4, 2)
idle(200)
say("in the match")

-- 8F:E8B0: $04E6 is 0 on the tally and 4 on HANDICAP ($051A set on both).
local seen = false
for _ = 1, 120000 do
	step()
	if rd(0x051A) ~= 0 and rd(0x04E6) == 0 and frame > 3000 then
		seen = true
		break
	end
end
say("tally up: " .. tostring(seen))
idle(120)
client.screenshot(lib.OUT .. "vs2end_tally.png")
hold("Right", 4)
idle(30)
say(string.format("capsule 04DA=%d", rd(0x04DA)))
client.screenshot(lib.OUT .. "vs2end_end.png")
hold("Start", 4)
-- A shot every 6 frames, for how the new record's colour behaves over time.
for i = 1, 170 do
	idle(6)
	client.screenshot(string.format("%svs2end_d%03d.png", lib.OUT, i))
	if i % 20 == 0 then client.screenshot(string.format("%svs2end_after%d.png", lib.OUT, i / 20)) end
end
f:close()
client.exit()
