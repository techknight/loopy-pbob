-- snd_watch.lua: the original's sound commands under play, for Phase 4.
-- Polls the 65816's sound ring every frame -- $0502 (port 0), $050A
-- (port 2 = the slot), $0512 (port 3 = the id), $04F6 the write index
-- (sub_05B8BB) -- and logs every entry queued, so the site table in
-- docs/audio.md can be checked against what the game actually sends
-- from the title through a 1P round. Walks the menus into 1P PLAY, FROM
-- THE BEGINNING, then fires a shot every 50 frames. Verification of a
-- code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "snd_watch.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function rd8(a) return memory.read_u8(a, "WRAM") end
local frame = 0
local last_w = rd8(0x04F6)
local function poll()
	local w = rd8(0x04F6)
	while last_w ~= w do
		say(string.format("f%05d port0=%02X slot=%02X id=%02X", frame,
		                  rd8(0x0502 + last_w), rd8(0x050A + last_w), rd8(0x0512 + last_w)))
		last_w = (last_w + 1) % 8
	end
end
local function step(n)
	for _ = 1, n do emu.frameadvance() frame = frame + 1 poll() end
end
local function press(btn, hold)
	joypad.set({ [btn] = true }, 1)
	step(hold)
	joypad.set({ [btn] = false }, 1)
end

step(400)
local guard = 0
while memory.read_u16_le(0x0520, "WRAM") == 0 and guard < 40 do
	press("Start", 4)
	step(56)
	guard = guard + 1
end
say("menu after " .. guard)
press("Start", 4)   -- 1P PLAY
step(60)
press("Start", 4)   -- FROM THE BEGINNING
step(400)
for i = 1, 30 do
	if i % 3 == 1 then press("Left", 8) end
	if i % 3 == 2 then press("Right", 8) end
	press("B", 2)
	step(48)
end
say("done")
f:close()
client.exit()
