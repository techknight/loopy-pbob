-- fx74_challenge.lua: CHALLENGE RECORD in the original, for the port's
-- Phase 3. From the title: Start, the mode menu, Down twice, Start.
-- Then 2400 frames with the mode's WRAM logged every 8 frames (shot
-- state $0852, BUBBLE counter $0972 (BCD), cadence bonus $0A46, field
-- count $08A2, card timer $0AEC, loss flag $098E, deal-in counter
-- $0896, pop count $0A5A, round exit $0838, mode $0A48), a screenshot
-- every 8 frames, and WRAM/VRAM dumps early in play and at the end.
-- Shots are fired every 40 frames with the aim swung about so the
-- field actually changes. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "challenge.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
say(string.format("menu up after %d Starts, items=%d", guard, rd(0x0520)))
for _ = 1, 2 do lib.press("Down", 4) lib.wait(16) end
lib.press("Start", 4)
client.screenshot(lib.OUT .. "ch_menu.png")

local frame = 0
local dumped = false
local aim = 0
for i = 1, 300 do
	say(string.format("f%04d 0A48=%d 0A46=%d 0852=%d 0972=%04X 08A2=%d 0AEC=%d 098E=%04X 0896=%d 0A5A=%d 0838=%04X 08D2=%d 0B00=%d",
	                  frame, rd(0x0A48), rd(0x0A46), rd(0x0852), rd(0x0972), rd(0x08A2),
	                  rd(0x0AEC), rd(0x098E), rd(0x0896), rd(0x0A5A), rd(0x0838), rd(0x08D2), rd(0x0B00)))
	client.screenshot(lib.OUT .. string.format("ch_%04d.png", frame))
	if not dumped and rd(0x0A48) == 5 and frame >= 240 then
		dumped = true
		lib.dump_gfx_state("ch_play")
	end
	if frame >= 300 and frame % 40 == 0 then
		aim = (aim + 1) % 3
		if aim == 1 then lib.press("Left", 6) elseif aim == 2 then lib.press("Right", 6) end
		lib.press("B", 2)
	end
	lib.wait(8)
	frame = frame + 8
end
lib.dump_gfx_state("ch_end")
say("done")
f:close()
client.exit()
