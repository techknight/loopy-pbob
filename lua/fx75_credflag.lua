-- fx75_credflag.lua: the "had credits" flag $0B06 through a normal 1P
-- start, for Phase 5's B4 (the ending's third arm). The reset clears it
-- (85:8028 zeroes $0000..$0B08), the password decoder sets it from the
-- credit nibble (8F:90EF..90FA) -- and the mode menu sets it to 1 the
-- moment 1P PLAY or VS PLAY is picked off the top page (8F:A6DE, the
-- `$051A == 0` arm of the confirm). So a game started FROM THE BEGINNING
-- should carry $0B06 = 1 into play, which is what this logs, from
-- power-on through the title, the menu, page 1 and the first round.
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "credflag.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end
local function snap(tag)
	say(string.format("%-12s 0B06=%d 0B04=%d 051A=%d 04D8=%d 0520=%d 0A48=%d 0824=%d 1FFB=%d",
	                  tag, rd(0x0B06), rd(0x0B04), rd(0x051A), rd(0x04D8),
	                  rd(0x0520), rd(0x0A48), rd(0x0824),
	                  memory.read_u8(0x1FFB, "WRAM")))
end

snap("boot")
lib.wait(400)
snap("t400")
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
snap("menu")
client.screenshot(lib.OUT .. "cf_menu.png")
-- 1P PLAY is the top item: confirming it opens page 1 ($051A = 1).
lib.press("Start", 4)
lib.wait(30)
snap("page1")
client.screenshot(lib.OUT .. "cf_page1.png")
-- FROM THE BEGINNING is page 1's item 0 (8F:A6ED: $B4 == 0 -> start).
lib.press("Start", 4)
lib.wait(30)
snap("started")
for i = 1, 30 do
	lib.wait(30)
	snap("t+" .. i * 30)
end
client.screenshot(lib.OUT .. "cf_play.png")
say("done")
f:close()
client.exit()
