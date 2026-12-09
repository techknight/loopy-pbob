-- fx44_vs.lua: enter VS PLAY from the menu and log the versus-mode state
-- variables so the port's VS work can be traced to observed values rather
-- than guessed from the disassembly alone.
--
-- Logs: $0824 versus flag, $0822 active player, $0ABC/$0ABE (per-player
-- counters the continue screen accumulates), $0A42/$0A44 (per-player level
-- feeding the cadence tables at $80:AC02), $0B3E/$0B40/$0B42 options,
-- $0994 loser bits, $095C/$095E win tallies, the two garbage gauges
-- ($08EA/$08EC pending, $08EE/$08F0 committed) and both grids.
--
-- Snes9x core (WRAM only). Screenshots to lua/out/vs_*.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local W = {
	versus = 0x0824, player = 0x0822, single_pad = 0x0826,
	abc = 0x0ABC, abe = 0x0ABE,
	lvl1 = 0x0A42, lvl2 = 0x0A44,
	opt_diff = 0x0B3E, opt_b40 = 0x0B40, opt_b42 = 0x0B42,
	loser = 0x0994, win1 = 0x095C, win2 = 0x095E,
	tot1 = 0x0960, tot2 = 0x0962,
	pend1 = 0x08EA, pend2 = 0x08EC,
	comm1 = 0x08EE, comm2 = 0x08F0,
	snap1 = 0x08F2, snap2 = 0x08F4,
	busy1 = 0x08E6, busy2 = 0x08E8,
	cnt1 = 0x08A2, cnt2 = 0x08A4,
	shots1 = 0x08D2, shots2 = 0x08D4,
	pop1 = 0x08B2, pop2 = 0x08B4,
	mask1 = 0x08AE, mask2 = 0x08B0,
	state1 = 0x0852, state2 = 0x0854,
	aim1 = 0x08BA, aim2 = 0x08BC,
	phase1 = 0x0856, phase2 = 0x0858,
	intro = 0x098C, clear = 0x098E, round = 0x0992,
	drop1 = 0x08CA, drop2 = 0x08CC,
}

local GRID1 = 0x1D200
local GRID2 = 0x1D300

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vs.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

local function snapshot(tag)
	local parts = {}
	local names = {}
	for k in pairs(W) do names[#names + 1] = k end
	table.sort(names)
	for _, k in ipairs(names) do
		parts[#parts + 1] = string.format("%s=%04X", k, rd(W[k]))
	end
	say(string.format("[%s] f=%d %s", tag, emu.framecount(),
	                  table.concat(parts, " ")))
end

local function grid(base)
	local rows = {}
	for r = 0, 12 do
		local cells = {}
		for c = 0, 7 do
			cells[#cells + 1] =
			    string.format("%X", rd(base + r * 0x10 + c * 2) % 16)
		end
		rows[#rows + 1] = table.concat(cells)
	end
	return table.concat(rows, "/")
end

local function dump_grids(tag)
	say(string.format("[%s] P1 %s", tag, grid(GRID1)))
	say(string.format("[%s] P2 %s", tag, grid(GRID2)))
end

-- Intro/copyright screens, then the title. Mash Start until the mode
-- menu is up: $0520 is its item count, zero everywhere else.
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")
lib.wait(30)
snapshot("menu")
client.screenshot(lib.OUT .. "vs_menu.png")

-- Menu: 1P PLAY / VS PLAY / CHALLENGE / OPTION -- one Down, then select.
lib.press("Down", 4)
lib.wait(30)
client.screenshot(lib.OUT .. "vs_menu_sel.png")
lib.press("Start", 4)
lib.wait(90)
snapshot("after-select")
client.screenshot(lib.OUT .. "vs_after_select.png")

-- Whatever screen follows (setup / character select), sit on it for a
-- while taking shots, mashing nothing, so its own idle state is visible.
for i = 1, 8 do
	lib.wait(60)
	client.screenshot(string.format("%svs_wait_%02d.png", lib.OUT, i))
	snapshot("wait" .. i)
end

-- Then push Start a few times to get through it into the round.
for i = 1, 6 do
	lib.press("Start", 4)
	lib.wait(90)
	client.screenshot(string.format("%svs_go_%02d.png", lib.OUT, i))
	snapshot("go" .. i)
end

dump_grids("round-start")

-- Play out a while: fire repeatedly and watch the gauges move.
for i = 1, 40 do
	lib.press("B", 4)
	lib.wait(45)
	snapshot("shot" .. i)
	if i % 5 == 0 then
		client.screenshot(string.format("%svs_play_%02d.png", lib.OUT, i))
		dump_grids("shot" .. i)
	end
end

say("done")
f:close()
client.exit()
