-- fx82_panelflag.lua: the life of $098A, the flag sub_00FE43 tests
-- before it builds the landing sparkle's and the glint's OAM (80:FE59),
-- and of $09FE beside it (80:BDF4, the pad-block bypass).
--
-- From level1.State (round 1, playing): idle through a HURRY UP banner
-- and its auto-fire, then fire by hand with the banner up, then idle
-- again. Every frame on which $098A, $09FE or $098C changes is logged
-- with the idle counter, so the sites that set and clear them can be
-- matched against the listing (sub_00EF83 / sub_00F052 / 8C:8010 set,
-- sub_00EF5B clears).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local log = assert(io.open(lib.OUT .. "panelflag.log", "w"))
local function say(s)
	log:write(s .. "\n")
	log:flush()
	console.log(s)
end

local last = {}
local function watch(n, extra)
	local a, b, c = rd(0x098A), rd(0x09FE), rd(0x098C)
	if a ~= last.a or b ~= last.b or c ~= last.c then
		say(string.format("f%05d 098A=%04X 09FE=%04X 098C=%04X 0896=%04X 08A2=%04X %s",
		                  n, a, b, c, rd(0x0896), rd(0x08A2), extra or ""))
		last.a, last.b, last.c = a, b, c
	end
end

savestate.load(lib.OUT .. "level1.State")
local n = 0
say("start: 098A=" .. string.format("%04X", rd(0x098A)))
-- 1. Idle 900 frames: the banner comes and the auto-fire goes.
for _ = 1, 900 do
	watch(n, "idle")
	emu.frameadvance()
	n = n + 1
end
-- 2. Idle until the banner is up again (the flag goes nonzero), then
-- fire by hand and watch 300 more frames.
local armed = false
for _ = 1, 900 do
	watch(n, "idle2")
	if not armed and rd(0x098A) ~= 0 and n > 1000 then
		armed = true
		say(string.format("f%05d manual fire with the banner up", n))
		lib.press("B", 4)
	end
	emu.frameadvance()
	n = n + 1
end
for _ = 1, 300 do
	watch(n, "after")
	emu.frameadvance()
	n = n + 1
end
say("fx82 done")
log:close()
client.exit()
