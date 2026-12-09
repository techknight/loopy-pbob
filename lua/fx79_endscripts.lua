-- fx79_endscripts.lua: the launcher crews' round-END scripts, live, for
-- Phase 6 (docs/assets.md register item 5: "data-verified only").
--
-- Two things were extracted from the ROM and never seen running: the
-- default crew's win dance / lose tumble (sub_00EA96, $EA04/$EA16/$EA20/
-- $EA5A) and the ten computer characters' win/lose pairs ($85:DE38) with
-- the lose extras ids 2 and 8 add over channel A frames 12-14
-- ($85:C7EC). This reaches every one of them honestly:
--   A. 1P, the default crew WINS: level1.State, then fx19's round-skip
--      trick (two same-colour cells, count 2, fire) clears the round.
--      (The 1P LOSS is lua/out/realover.log from fx62.)
--   B. Versus against the computer at levels 1..10 (ids 1-8, 10, 9 via
--      $85:F649), each to a WIN (P2's shots-until-compress $08D4 held
--      at 1 so every computer shot drops its ceiling) and to a LOSS
--      ($08D2 held at 1 and B pressed, fx62's way). The level is forced
--      by holding $0ABE from the OPPONENT? pick until play starts, and
--      $0900 is logged so the id the round really used is on record.
-- From the frame $0906 goes nonzero, 240 frames of: both players'
-- channel frames ($0928/$092A A, $0938/$093A B), the sway $0918/$091A,
-- the loser mask $0994, BizHawk's lag flag (a frame the game's main loop
-- missed: the steppers repeat), and the OAM shadow groups the crews draw
-- into (1P: 19/20 crew, 17 hatch, 18 extras; versus: 13/14 P1, 15/16
-- P2, 9/11 hatches, 10/12 the extras one group above each hatch).
-- Screenshots at +30 and +120. tools/crewcheck.py replays the scripts
-- against the log. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "endscripts.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function group(slot)
	local out = {}
	for k = 0, 3 do
		local o = 0x0112 + slot * 16 + k * 4
		out[#out + 1] = string.format("%04X/%04X", rd(o), rd(o + 2))
	end
	return table.concat(out, " ")
end

-- `lag` is BizHawk's flag for a frame on which the game did not read the
-- pads -- the main loop missed the vblank. The channel steppers live in
-- that loop, so a lagged frame repeats the last frame of every crew,
-- and the log has to say which frames those were.
local function logrun(tag, groups, frames)
	local shots = { [30] = true, [120] = true }
	for n = 0, frames - 1 do
		say(string.format("%s n%03d 0906=%04X 0994=%04X A=%02X/%02X B=%02X/%02X sway=%04X/%04X dir=%04X/%04X lift=%04X id=%04X/%04X lag=%d tA=%04X/%04X tB=%04X/%04X",
		                  tag, n, rd(0x0906), rd(0x0994), rd(0x0928), rd(0x092A),
		                  rd(0x0938), rd(0x093A), rd(0x0918), rd(0x091A),
		                  rd(0x0914), rd(0x0916), rd(0x0910), rd(0x08FE), rd(0x0900),
		                  emu.islagged() and 1 or 0,
		                  rd(0x0924), rd(0x0926), rd(0x0934), rd(0x0936)))
		for _, g in ipairs(groups) do
			say(string.format("%s n%03d g%02d %s", tag, n, g, group(g)))
		end
		if shots[n] then
			client.screenshot(string.format("%ses_%s_%03d.png", lib.OUT, tag, n))
		end
		emu.frameadvance()
	end
end

local function wait_over(limit)
	for _ = 1, limit do
		if rd(0x0906) ~= 0 then return true end
		emu.frameadvance()
	end
	return false
end

-- ---- A. 1P win ---------------------------------------------------------
local GRID, COUNT = 0x1D200, 0x08A2
savestate.load(lib.OUT .. "level1.State")
lib.wait(120)
for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
memory.write_u8(GRID + 6, 2, "WRAM")
memory.write_u8(GRID + 8, 2, "WRAM")
memory.write_u16_le(COUNT, 2, "WRAM")
memory.write_u8(0x08D2, 9, "WRAM")
lib.press("B", 4)
if wait_over(900) then
	say("== 1pwin")
	logrun("1pwin", { 17, 18, 19, 20 }, 240)
else
	say("== 1pwin: never ended")
end

-- ---- B. versus against the computer ------------------------------------
-- Boot to the mode menu once and keep it.
client.reboot_core()
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")
lib.wait(30)
local MENU = lib.OUT .. "es_menu.State"
savestate.save(MENU)

local function vs_run(level, lose)
	local tag = string.format("vs%02d%s", level, lose and "lose" or "win")
	savestate.load(MENU)
	lib.press("Down", 4)          -- VS PLAY
	lib.wait(30)
	lib.press("Start", 4)
	lib.wait(120)
	lib.press("Start", 4)         -- OPPONENT? COMPUTER
	-- Hold the computer's level until the round is running.
	local g2 = 0
	while memory.read_u8(0x1FFB, "WRAM") ~= 1 and g2 < 2000 do
		wr(0x0ABE, level)
		emu.frameadvance()
		g2 = g2 + 1
	end
	say(string.format("== %s picked abc=%04X abe=%04X id=%04X/%04X playing=%d",
	                  tag, rd(0x0ABC), rd(0x0ABE), rd(0x08FE), rd(0x0900),
	                  memory.read_u8(0x1FFB, "WRAM")))
	lib.wait(200)                 -- past the ROUND card
	local n, ended = 0, false
	while n < 6000 do
		if rd(0x0906) ~= 0 then ended = true break end
		if lose then
			wr(0x08D2, 1)
			if n % 60 == 0 then joypad.set({ B = true }, 1) end
		else
			wr(0x08D4, 1)
		end
		emu.frameadvance()
		n = n + 1
	end
	say(string.format("%s ended=%s after %d frames 0994=%04X", tag, tostring(ended), n, rd(0x0994)))
	if ended then
		-- Versus slots ($80:E3D0 / $EB46 / $E2DC by mode): crews 13/14
		-- (P1) and 15/16 (P2), hatches 9 and 11, and the lose extras
		-- land one group above each hatch, 10 and 12.
		logrun(tag, { 9, 10, 11, 12, 13, 14, 15, 16 }, 240)
	end
end

for level = 1, 10 do
	vs_run(level, false)
	vs_run(level, true)
end
say("done")
f:close()
client.exit()
