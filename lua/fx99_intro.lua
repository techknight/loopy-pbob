-- fx99_intro.lua: the round intro on the original. Holds Left through the ROUND
-- card, then idles to the auto-fire, logging the intro $098C, $098E, the fire
-- hold $0AEC, the shot state $0852, the aim $08BA and the hurry script $094C.
-- Then reloads the round start and presses fire every other frame. Verification.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local f = assert(io.open(lib.OUT .. "intro.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end
local tries = 0
lib.wait(300)
while not (rd(0x0A6E) == 0 and rd(0x098C) > 0 and rd(0x0992) >= 1) and tries < 400 do
	lib.press("Start", 4)
	lib.wait(30)
	tries = tries + 1
end
say(string.format("in round: tries=%d 098C=%d 0992=%d 0852=%d", tries, rd(0x098C), rd(0x0992), rd(0x0852)))
while rd(0x098C) == 0 do emu.frameadvance() end
local st = memorysavestate.savecorestate()
local fr, last = 0, ""
local firedat
while fr < 1200 do
	local b = nil
	if rd(0x098C) > 0 then b = { Left = true } end
	lib.wait(1, b)
	fr = fr + 1
	local s = string.format("098C=%d 098E=%d 0990=%d 0AEC=%d 0852=%d 08BA=%d 0950=%d", rd(0x098C), rd(0x098E), rd(0x0990), rd(0x0AEC), rd(0x0852), rd(0x08BA), rd(0x0950))
	if s ~= last and (fr % 20 == 0 or rd(0x098C) == 0 and fr < 260 or rd(0x0852) ~= 0) then say(string.format("idle f%04d %s", fr, s)) last = s end
	if rd(0x0852) ~= 0 and not firedat then firedat = fr say("idle FIRED at " .. fr) end
	if firedat and fr > firedat + 5 then break end
end
memorysavestate.loadcorestate(st)
fr, firedat, last = 0, nil, ""
while fr < 500 do
	local b = nil
	if rd(0x098C) == 0 and fr % 2 == 0 then b = { A = true } end
	lib.wait(1, b)
	fr = fr + 1
	local s = string.format("098C=%d 0AEC=%d 0852=%d", rd(0x098C), rd(0x0AEC), rd(0x0852))
	if rd(0x098C) == 0 and s ~= last and not firedat then say(string.format("mash f%04d %s", fr, s)) last = s end
	if rd(0x0852) ~= 0 and not firedat then firedat = fr say("mash FIRED at " .. fr) break end
end
f:close()
client.exit()
