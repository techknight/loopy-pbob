-- fx45_vsatk.lua: watch the VS attack chain frame by frame.
--
-- Logs every change to the per-player gauges -- $08EA/$08EC pending,
-- $08EE/$08F0 committed, $08F2/$08F4 latched -- next to the shot states
-- $0852/$0854, the bubble counts $08A2/$08A4 and the rain counter
-- $0892/$0894, so the port's version of sub_00A53B / sub_00A8E8 can be
-- checked against the original's own numbers. Also prints the option
-- word $0B40 and the computer flags $0ABC/$0ABE, which pick the tables
-- at $80:AC20 / $80:AC34.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local A = {
	pend1 = 0x08EA, pend2 = 0x08EC,
	comm1 = 0x08EE, comm2 = 0x08F0,
	snap1 = 0x08F2, snap2 = 0x08F4,
	rain1 = 0x0892, rain2 = 0x0894,
	full1 = 0x0896, full2 = 0x0898,
	cols1 = 0x089A, cols2 = 0x089C,
	st1 = 0x0852, st2 = 0x0854,
	cnt1 = 0x08A2, cnt2 = 0x08A4,
	busy1 = 0x08E6, busy2 = 0x08E8,
}
local ORDER = {
	"st1", "st2", "cnt1", "cnt2", "busy1", "busy2",
	"pend1", "pend2", "comm1", "comm2", "snap1", "snap2",
	"rain1", "rain2", "full1", "full2", "cols1", "cols2",
}

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vsatk.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

-- Menu -> VS PLAY -> COMPUTER -> round.
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(90)
lib.press("Start", 4)   -- OPPONENT? COMPUTER
lib.wait(120)
lib.press("Start", 4)   -- through the character card
lib.wait(240)

say(string.format("opt $0B40=%04X $0B42=%04X cpu $0ABC=%04X $0ABE=%04X"
                  .. " lvl $0A42=%04X $0A44=%04X",
                  rd(0x0B40), rd(0x0B42), rd(0x0ABC), rd(0x0ABE),
                  rd(0x0A42), rd(0x0A44)))

local prev = {}
local function line(tag)
	local parts = {}
	for _, k in ipairs(ORDER) do
		parts[#parts + 1] = string.format("%s=%04X", k, rd(A[k]))
	end
	return string.format("%6d %s %s", emu.framecount(), tag,
	                     table.concat(parts, " "))
end

local function changed()
	local diff = false
	for _, k in ipairs(ORDER) do
		local v = rd(A[k])
		if prev[k] ~= v then diff = true end
		prev[k] = v
	end
	return diff
end

changed()
local fire = 0
for i = 1, 7200 do
	-- Keep player 1 shooting so the exchange actually happens.
	if i % 40 == 0 then
		joypad.set({ B = true }, 1)
		fire = fire + 1
	end
	emu.frameadvance()
	if changed() then say(line("*")) end
	if i % 600 == 0 then
		client.screenshot(string.format("%svsatk_%02d.png", lib.OUT,
		                                i / 600))
	end
end

say("done after " .. fire .. " shots")
f:close()
client.exit()
