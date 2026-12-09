-- nav_level1.lua: boot the US ROM into 1P level 1, state-driven.
--
-- WRAM state flags (found by diffing menu/round-card/in-play dumps):
--   0x920E: 0 in menus, 1 once the 1P game has been entered
--   0x1FFB: 1 only during active play (0 while the ROUND card is up)
--
-- Mash Start until 0x920E flips, wait for 0x1FFB, settle, then dump
-- everything and save the reusable in-play savestate. Finally probe which
-- button fires the launcher: load the state, press one button, screenshot.
--
-- Run: scripts/run-bizhawk.ps1 -Lua lua\nav_level1.lua

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function in_game()
	return memory.read_u8(0x920E, "WRAM") == 1
end

local function playing()
	return memory.read_u8(0x1FFB, "WRAM") == 1
end

-- Through logos and menus: title -> MODES -> WHERE TO START -> game.
local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end
assert(in_game(), "never reached the 1P game")
console.log("nav: in game after " .. tries .. " Start presses, frame "
            .. emu.framecount())

while not playing() do emu.frameadvance() end
lib.wait(90) -- settle: card wipe finishes, launcher idle

lib.dump_gfx_state("level1")
savestate.save(lib.OUT .. "level1.State")
console.log("nav: level1.State saved at frame " .. emu.framecount())

-- Button probe: which input fires? One press from an identical state each
-- time; 40 frames is enough for a shot to be visibly in flight or stuck.
for _, btn in ipairs({ "B", "A", "Y", "X", "L", "R", "Up" }) do
	savestate.load(lib.OUT .. "level1.State")
	lib.press(btn, 4)
	lib.wait(40)
	client.screenshot(lib.OUT .. "probe_" .. btn .. ".png")
	lib.dump("WRAM", lib.OUT .. "probe_" .. btn .. "_wram.bin")
end

console.log("nav_level1: done")
client.exit()
