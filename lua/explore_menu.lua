-- explore_menu.lua: map the menu flow from power-on to 1P gameplay.
--
-- Discovery-only (see README/docs): drives the SNES game with scheduled
-- button presses and screenshots after each, so the deterministic navigation
-- for the real ripping scripts can be written from the results.
--
-- Run: EmuHawk.exe --lua=lua\explore_menu.lua "snes\Bust-A-Move (USA).sfc"

local OUT = os.getenv("PB_BIZ_OUT") or "G:/LoopyPbob/loopy-pbob/lua/out/"

-- One entry per phase: wait this many frames, then hold the button for 2
-- frames, then screenshot. Start mashing carries through logos/title; A
-- confirms menu entries.
local schedule = {}
for i = 1, 14 do schedule[#schedule + 1] = { wait = 110, btn = "Start" } end
for i = 1, 6 do schedule[#schedule + 1] = { wait = 110, btn = "A" } end
for i = 1, 4 do schedule[#schedule + 1] = { wait = 110, btn = "Start" } end
-- Long tail: let whatever state we reached play out, shooting periodically.
for i = 1, 6 do schedule[#schedule + 1] = { wait = 240, btn = "B" } end

local function advance(n, buttons)
	for _ = 1, n do
		if buttons then joypad.set(buttons, 1) end
		emu.frameadvance()
	end
end

console.log("explore_menu: writing to " .. OUT)

for i, step in ipairs(schedule) do
	advance(step.wait, nil)
	advance(2, { [step.btn] = true })
	client.screenshot(string.format("%sexplore_%02d_%s.png", OUT, i, step.btn))
end

savestate.save(OUT .. "explore_end.State")
console.log("explore_menu: done at frame " .. emu.framecount())
client.exit()
