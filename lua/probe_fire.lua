-- probe_fire.lua: from the in-play savestate, find the fire control.
--
-- Face buttons alone did nothing; L/R rotate the aimer. Tests here:
--   idle    - 900 frames untouched. Real play must hurry-up auto-fire
--             (~10 s), so this is a liveness test of the state itself.
--   aimB/A  - rotate first, then press a face button.
--   Left    - d-pad aim check.
--   Select  - the remaining unprobed button.
--   holdB   - a long 30-frame hold.
--
-- Run: scripts/run-bizhawk.ps1 -Lua lua\probe_fire.lua

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local STATE = lib.OUT .. "level1.State"

local function shot(name)
	client.screenshot(lib.OUT .. "fire_" .. name .. ".png")
	lib.dump("WRAM", lib.OUT .. "fire_" .. name .. "_wram.bin")
end

-- 1: liveness / hurry-up
savestate.load(STATE)
lib.wait(450)
shot("idle450")
lib.wait(450)
shot("idle900")

-- 2: aim then B
savestate.load(STATE)
lib.wait(2, { R = true })
lib.wait(20, { R = true })
lib.press("B", 8)
lib.wait(60)
shot("aimB")

-- 3: aim then A
savestate.load(STATE)
lib.wait(20, { R = true })
lib.press("A", 8)
lib.wait(60)
shot("aimA")

-- 4: d-pad left
savestate.load(STATE)
lib.wait(20, { Left = true })
shot("dpadLeft")

-- 5: Select
savestate.load(STATE)
lib.press("Select", 8)
lib.wait(60)
shot("select")

-- 6: long B hold
savestate.load(STATE)
lib.wait(30, { B = true })
lib.wait(60)
shot("holdB")

console.log("probe_fire: done")
client.exit()
