-- probe_fire2.lua: fire-button retest, waiting out the ROUND-card wipe.
--
-- level1.State was saved while the card wipe still had ~30 frames to run,
-- and the wipe eats button edges -- which is why every earlier fire press
-- was ignored while aiming (level-triggered) still worked. Wait 120 frames
-- after load, then press.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local STATE = lib.OUT .. "level1.State"

local function shot(name)
	client.screenshot(lib.OUT .. "fire2_" .. name .. ".png")
	lib.dump("WRAM", lib.OUT .. "fire2_" .. name .. "_wram.bin")
end

for _, btn in ipairs({ "B", "A", "Y" }) do
	savestate.load(STATE)
	lib.wait(120)
	lib.press(btn, 4)
	lib.wait(30)
	shot(btn .. "_t30")
	lib.wait(90)
	shot(btn .. "_t120")
end

console.log("probe_fire2: done")
client.exit()
