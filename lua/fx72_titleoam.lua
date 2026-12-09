-- fx72_titleoam.lua: the title screen's OAM shadow ($0112 low table,
-- $0312 high bits) with the characters on screen, dumped as WRAM with
-- a screenshot at three moments, to find which code places the two
-- ground-shadow ovals under Bub and Bob (extractor TITLE_SPRITES).
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

lib.wait(520)
for i = 1, 3 do
	client.screenshot(lib.OUT .. string.format("titleoam_%d.png", i))
	lib.dump("WRAM", lib.OUT .. string.format("titleoam_%d_wram.bin", i))
	lib.wait(40)
end
client.exit()
