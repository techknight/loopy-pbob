-- fx76_bdscroll.lua: the per-theme backdrop animation, for Phase 5's D6.
-- The theme loader keeps bits 0-1 of the flag byte at $80:CA15[2*theme
-- + vs] in $08D6 (80:CA96..CA9D), and sub_00D223 (called every in-play
-- frame from 80:BD20) drives the backdrop's middle-band VOFS $7FD184
-- from it: 1 = a drift whose speed rides a triangle wave ($7FD188 the
-- phase, $7FD186 the accumulator, $7FD184 its high byte), 2 = four
-- 64-px steps every ten frames. On a clear (`$0990` = 1) the scroll is
-- run back to zero two lines a frame before the clear sequence may
-- start (80:D26F..D28C). Themes 2 (rounds 93-99) and 3 (rounds 16-22)
-- carry value 1, theme 13 (rounds 51-57, walk51.State from fx78) value
-- 2. Logs the three words a frame at a time, screenshots every 40
-- frames, and forces a clear part way to watch the gate. (walk16.State
-- turned out to be round 99 too -- `$08CE` in the log says so -- so
-- the "t3" run is a second theme-2 run; fx78's walk logged `$08D6` = 1
-- at rounds 16-22 on its way to 51.) Result, bdscroll.log replayed by
-- the port's recurrence: 0 mismatches for both arms with the open-bus
-- mask #$7F7F, 200 of 400 with #$7F00; the clear gate walks the drift
-- home by 2 a frame (0x68 -> 0 in 76 frames) and lets the step land on
-- a zero phase. Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "bdscroll.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function run(state, tag, frames, clear_at)
	if not io.open(lib.OUT .. state) then
		say(tag .. ": no state " .. state)
		return
	end
	savestate.load(lib.OUT .. state)
	say(string.format("== %s (%s) 08D6=%d 08D8=%04X 08CE=%d", tag, state,
	                  rd(0x08D6), rd(0x08D8), rd(0x08CE)))
	for n = 0, frames do
		if n == clear_at then
			memory.write_u16_le(0x08A2, 0, "WRAM")
			memory.write_u16_le(0x08A4, 0, "WRAM")
			say("-- field zeroed")
		end
		say(string.format("%s f%04d D184=%04X D186=%04X D188=%04X 0990=%04X 098C=%d 098E=%04X 1FFB=%d",
		                  tag, n, rd(0x1D184), rd(0x1D186), rd(0x1D188),
		                  rd(0x0990), rd(0x098C), rd(0x098E),
		                  memory.read_u8(0x1FFB, "WRAM")))
		if n % 40 == 0 then
			client.screenshot(string.format("%sbd_%s_%04d.png", lib.OUT, tag, n))
		end
		emu.frameadvance()
	end
end

run("walk16.State", "t3", 700, 420)
run("round99.State", "t2", 400, -1)
run("walk51.State", "t13", 700, 420)
say("done")
f:close()
client.exit()
