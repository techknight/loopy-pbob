-- fx48_vscard.lua: find out what draws the "BUB vs. BUBBLE BUSTER"
-- character card that sits between the OPPONENT? screen and the first
-- versus round.
--
-- The disassembly walk stalled: sub_0FE860 is the OPPONENT? menu and the
-- continue screen, sub_05BEF3 loads the in-round character sprites, and
-- neither draws the card. So sample the CPU's program bank once a frame
-- across the whole transition -- $8F means the bank-$8F screen engine,
-- $80/$85 means the in-game code -- alongside the engine's own scratch
-- variables, and shoot the screen often enough to line the two up.
--
-- Snes9x core (WRAM only). Screenshots to lua/out/vsc_*.png.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local W = {
	d2 = 0x04D2, d4 = 0x04D4, d6 = 0x04D6, d8 = 0x04D8,
	da = 0x04DA, dc = 0x04DC, de = 0x04DE, e2 = 0x04E2,
	e6 = 0x04E6, f0 = 0x04F0, s51a = 0x051A,
	abc = 0x0ABC, abe = 0x0ABE, ch1 = 0x08FE, ch2 = 0x0900,
	a42 = 0x0A42, a44 = 0x0A44, versus = 0x0824, player = 0x0822,
	intro = 0x098C, round = 0x0992, bright = 0x0384,
}

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vscard.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

-- Snes9x exposes a register table; print its keys once so the log records
-- what was actually available rather than what was assumed.
local regnames = {}
do
	local ok, regs = pcall(emu.getregisters)
	if ok and regs then
		for k in pairs(regs) do regnames[#regnames + 1] = k end
		table.sort(regnames)
	end
	say("registers: " .. table.concat(regnames, ","))
end

local function pcstr()
	local ok, regs = pcall(emu.getregisters)
	if not ok or not regs then return "?" end
	local pb = regs["PB"] or regs["DB"] or regs["K"] or 0
	local pc = regs["PC"] or 0
	return string.format("%02X:%04X", pb % 256, pc % 0x10000)
end

local names = {}
for k in pairs(W) do names[#names + 1] = k end
table.sort(names)

local function snapshot(tag)
	local parts = {}
	for _, k in ipairs(names) do
		parts[#parts + 1] = string.format("%s=%04X", k, rd(W[k]))
	end
	say(string.format("[%s] f=%d pc=%s %s", tag, emu.framecount(), pcstr(),
	                  table.concat(parts, " ")))
end

-- Intro/copyright, then the title. Mash Start until the mode menu is up.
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

-- 1P PLAY / VS PLAY / CHALLENGE / OPTION: one Down, then select.
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(120)
snapshot("opponent-screen")
client.screenshot(lib.OUT .. "vsc_opp.png")

-- Take COMPUTER (the default cursor) and follow every frame from there.
lib.press("Start", 4)
for i = 1, 900 do
	emu.frameadvance()
	snapshot("t" .. i)
	if i % 6 == 0 then
		client.screenshot(string.format("%svsc_%04d.png", lib.OUT, i))
	end
	-- Full graphics state at a few spread points, so whichever one lands
	-- on the card has its VRAM/OAM/CGRAM recorded.
	if i == 120 or i == 200 or i == 280 or i == 360 then
		lib.dump_gfx_state(string.format("vsc_st%03d", i))
	end
end

say("done")
f:close()
client.exit()
