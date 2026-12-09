-- fx68_optwalk.lua: the OPTION screen's items, values and WRAM.
--
-- sub_0FA56C runs it internally -- the 80:81B6 dispatch never sees
-- selection 3 -- so there is no entry for it in the three-page geometry
-- the port extracts. Five items: LEVELS, LEVELS OF COMPUTER, 1P VS 2P,
-- CONTROLLER SELECT, END. This walks each one, tries Right and Left on
-- it, screenshots every step and dumps WRAM either side so the value
-- words can be found by diffing rather than by reading the module.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "optwalk.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
for _ = 1, 3 do lib.press("Down", 4) lib.wait(16) end
lib.press("Start", 4)
lib.wait(90)
say("option screen: items=" .. rd(0x0520))
client.screenshot(lib.OUT .. "ow_enter.png")
lib.dump("WRAM", lib.OUT .. "ow_base.bin")

-- Item 0 is already selected. For each of the first three, try Right
-- four times then Left four times, then step down.
for item = 0, 2 do
	for k = 1, 4 do
		lib.press("Right", 4)
		lib.wait(14)
		client.screenshot(string.format("%sow_i%d_r%d.png", lib.OUT, item, k))
		lib.dump("WRAM", string.format("%sow_i%d_r%d.bin", lib.OUT, item, k))
	end
	for k = 1, 4 do
		lib.press("Left", 4)
		lib.wait(14)
		client.screenshot(string.format("%sow_i%d_l%d.png", lib.OUT, item, k))
	end
	lib.press("Down", 4)
	lib.wait(16)
	client.screenshot(string.format("%sow_to%d.png", lib.OUT, item + 1))
end

-- CONTROLLER SELECT, then back out of it.
lib.press("Start", 4)
lib.wait(90)
client.screenshot(lib.OUT .. "ow_ctrl.png")
lib.dump("WRAM", lib.OUT .. "ow_ctrl.bin")
for k = 1, 6 do
	lib.press("Down", 4)
	lib.wait(16)
	client.screenshot(string.format("%sow_ctrl_d%d.png", lib.OUT, k))
end
lib.press("Start", 4)
lib.wait(90)
client.screenshot(lib.OUT .. "ow_after_ctrl.png")
f:close()
client.exit()
