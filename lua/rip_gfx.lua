-- rip_gfx.lua: clean VRAM/CGRAM/OAM captures at the states the extractor
-- cares about: title screen, mode menu, and in-play round 1.
--
-- (The first graphics dumps were taken at the WHERE TO START menu by
-- accident -- wrong palettes; these replace them.) PB_TAG names outputs.
--
-- Run: scripts/run-bizhawk.ps1 -Lua lua\rip_gfx.lua [-Rom ...]

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local TAG = os.getenv("PB_TAG") or "us"

local function in_game() return memory.read_u8(0x920E, "WRAM") == 1 end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end

-- Boot to the title: mash Start only through the logos, then stop pressing
-- the moment the title art is up. The title is detectable by... nothing we
-- know generically, so capture on a timer with frequent screenshots and
-- dump at a few fixed points instead.
lib.wait(400)
lib.press("Start", 4) -- skip logos
lib.wait(300)         -- title should be up and settled
lib.dump_gfx_state("gfx_" .. TAG .. "_title")

lib.press("Start", 4) -- title -> MODES menu
lib.wait(240)
lib.dump_gfx_state("gfx_" .. TAG .. "_menu")

-- Into 1P play.
local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end
assert(in_game(), "never reached the 1P game")
while not playing() do emu.frameadvance() end
lib.wait(130)
lib.dump_gfx_state("gfx_" .. TAG .. "_play")

console.log("rip_gfx: done")
client.exit()
