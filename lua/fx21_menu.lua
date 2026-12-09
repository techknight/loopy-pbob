-- fx21_menu.lua: capture the mode-select menu pages (VRAM/CGRAM/OAM +
-- screenshots) for the port's menu implementation.
--
-- Flow (from docs/disasm.md): title -> Start -> MODES page (cursor 0-3:
-- 1P PLAY / VS PLAY / CHALLENGE RECORD / OPTION); 1P PLAY -> WHERE TO
-- START? page; VS PLAY -> its own page; OPTION -> option screen.
-- Title detection: $04DE is the title's attract-timeout countdown --
-- nonzero and decreasing only while the title loop runs.
--
-- Run: EmuHawk.exe --lua=lua\fx21_menu.lua "<ROM>"
-- Set PB_MENU_TAG=us|jp to tag the output files (default us).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local TAG = os.getenv("PB_MENU_TAG") or "us"

local function shot(name)
	client.screenshot(lib.OUT .. "menu_" .. TAG .. "_" .. name .. ".png")
end

local function w16(a)
	return memory.read_u16_le(a, "WRAM")
end

client.reboot_core()

-- Reach the title: press Start through the intro screens until the
-- title-loop countdown is live, then let go.
local on_title = false
for tries = 1, 12 do
	local a = w16(0x04DE)
	lib.wait(30)
	local b = w16(0x04DE)
	if a ~= 0 and b ~= 0 and b < a then
		on_title = true
		break
	end
	lib.press("Start", 2)
	lib.wait(80)
end
assert(on_title, "never detected the title loop via $04DE")
console.log("title detected at frame " .. emu.framecount()
            .. " 04DE=" .. w16(0x04DE))

-- Title -> MODES menu.
lib.press("Start", 2)
lib.wait(120)
lib.dump_gfx_state("menu_" .. TAG .. "_p0")
shot("p0_c0")
local menu0 = lib.OUT .. "menu_" .. TAG .. "_p0.State"
savestate.save(menu0)

-- Cursor tour of page 0.
for c = 1, 3 do
	lib.press("Down", 2)
	lib.wait(20)
	shot("p0_c" .. c)
end

-- 1P PLAY -> WHERE TO START?
savestate.load(menu0)
lib.wait(10)
lib.press("A", 2)
lib.wait(80)
lib.dump_gfx_state("menu_" .. TAG .. "_p1")
shot("p1_c0")
lib.press("Down", 2)
lib.wait(20)
shot("p1_c1")

-- CONTINUE -> password screen.
lib.press("A", 2)
lib.wait(80)
lib.dump_gfx_state("menu_" .. TAG .. "_pw")
shot("pw")

-- VS PLAY page.
savestate.load(menu0)
lib.wait(10)
lib.press("Down", 2)
lib.wait(20)
lib.press("A", 2)
lib.wait(80)
lib.dump_gfx_state("menu_" .. TAG .. "_p2")
shot("p2_c0")
lib.press("Down", 2)
lib.wait(20)
shot("p2_c1")

-- CHALLENGE RECORD (immediate start per the dispatch -- capture what
-- appears).
savestate.load(menu0)
lib.wait(10)
lib.press("Down", 2)
lib.press("Down", 2)
lib.wait(20)
lib.press("A", 2)
lib.wait(120)
shot("challenge_a")
lib.wait(240)
shot("challenge_b")
lib.dump_gfx_state("menu_" .. TAG .. "_challenge")

-- OPTION screen.
savestate.load(menu0)
lib.wait(10)
for i = 1, 3 do lib.press("Down", 2) end
lib.wait(20)
lib.press("A", 2)
lib.wait(80)
lib.dump_gfx_state("menu_" .. TAG .. "_opt")
shot("opt")

console.log("fx21 done")
client.exit()
