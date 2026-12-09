-- fx88_credit13.lua: the CONTINUE? screen's CREDIT line with 13 credits
-- in the original (sub_0FB4EE prints the digit 0x1B0 + ($0B04 & 15)).
-- From the title: Start, the mode menu, Start (1P PLAY), Start (FROM
-- THE BEGINNING). In play $0B04 is set to 13 and the deadline row is
-- filled, which is the loss; the screens that follow are shot every 8
-- frames for 600 frames. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "credit13.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
lib.press("Start", 4)
lib.wait(90)
lib.press("Start", 4)
lib.wait(700)
say(string.format("in play: 0B04=%d 0852=%d", rd(0x0B04), rd(0x0852)))
wr(0x0B04, 13)
for c = 0, 7 do wr(0x1D2B0 + c * 2, 0x0001) end
local frame = 0
for i = 1, 75 do
	say(string.format("f%04d 04DC=%d 04DA=%d 0B04=%d 051A=%d", frame, rd(0x04DC), rd(0x04DA), rd(0x0B04), rd(0x051A)))
	client.screenshot(lib.OUT .. string.format("credit13_%04d.png", frame))
	lib.wait(8)
	frame = frame + 8
end
f:close()
client.exit()
