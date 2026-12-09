-- fx31_tracercard.lua: consecutive frames of the round intro, to settle
-- whether the aim tracer's dots are drawn over the ROUND card.
--
-- sub_009BC5 dithers the trail by frame parity ((iter & 0x10) ==
-- ((frame & 1) << 4)), so any single shot has a coin's chance of catching
-- an empty half -- which is why the fx23 card captures show no dots.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

savestate.load(lib.OUT .. "menu_us_p0.State")
lib.wait(10)
lib.press("A", 2)
lib.wait(40)
lib.press("A", 2)
-- Wait for the field to be dealt (the card is up through the intro).
for _ = 1, 900 do
	emu.frameadvance()
	if memory.read_u16_le(0x08A2, "WRAM") >= 8 then break end
end
-- The card goes up 40 frames into the 160-frame intro.
lib.wait(70)
for i = 1, 12 do
	client.screenshot(string.format("%stracard_%02d.png", lib.OUT, i))
	emu.frameadvance()
end
client.exit()
