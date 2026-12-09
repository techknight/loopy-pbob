-- fx92_snd_states.lua: which sound goes with which event on the original.
-- Polls the sound ring as snd_watch.lua does and logs each id queued with the
-- player state ($0852), the shots-to-compress count ($08D2), and the number of
-- bubbles on the field, while playing 1P with random aim. Answers three
-- questions about docs/audio.md's site table: does $0A come at the ceiling
-- compress or at the fallers, does $07 come at the fallers, and does a reload
-- send $10. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function rd8(a) return memory.read_u8(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "snd_states.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function count()
	local n = 0
	for r = 0, 15 do
		for c = 0, 7 do
			if rd(0x1D200 + r * 0x10 + c * 2) ~= 0 then n = n + 1 end
		end
	end
	return n
end

local frame, last_w, last_state, last_08d2 = 0, rd8(0x04F6), -1, -1
local counts = {}
local function poll()
	local w = rd8(0x04F6)
	while last_w ~= w do
		local slot, id = rd8(0x050A + last_w), rd8(0x0512 + last_w)
		if slot == 9 then
			counts[id] = (counts[id] or 0) + 1
			say(string.format("f%06d SFX %02X  state=%d 08D2=%d cells=%d",
			    frame, id, rd(0x0852), rd(0x08D2), count()))
		end
		last_w = (last_w + 1) % 8
	end
	local s, d = rd(0x0852), rd(0x08D2)
	if s ~= last_state then
		say(string.format("f%06d state %d->%d cells=%d", frame, last_state, s, count()))
		last_state = s
	end
	if d ~= last_08d2 then
		say(string.format("f%06d 08D2 %d->%d", frame, last_08d2, d))
		last_08d2 = d
	end
end

local function step(buttons)
	if buttons then joypad.set(buttons, 1) end
	emu.frameadvance()
	frame = frame + 1
	poll()
end

client.speedmode(800)
for _ = 1, 400 do step() end
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	for _ = 1, 4 do step({ Start = true }) end
	for _ = 1, 56 do step() end
	guard = guard + 1
end
for _ = 1, 4 do step({ Start = true }) end
for _ = 1, 90 do step() end
for _ = 1, 4 do step({ Start = true }) end
for _ = 1, 700 do step() end
say("--- in play ---")

math.randomseed(12345)
for shot = 1, 400 do
	local dir = math.random(0, 1) == 0 and "Left" or "Right"
	for _ = 1, math.random(0, 50) do step({ [dir] = true }) end
	for _ = 1, 2 do step({ B = true }) end
	for _ = 1, 70 do step() end
	-- Cards, CONTINUE? and the like take Start; in play it would pause,
	-- so only when the game is not in its shot states.
	if rd(0x0852) == 0 and rd(0x0838) ~= 0 then
		for _ = 1, 2 do step({ Start = true }) end
	end
end
local t = {}
for id, n in pairs(counts) do t[#t + 1] = string.format("%02X:%d", id, n) end
table.sort(t)
say("totals " .. table.concat(t, " "))
f:close()
client.exit()
