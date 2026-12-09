-- fx24_clearcard.lua: capture the ROUND CLEAR -> SEC/PTS bonus card
-- sequence, as a cross-check of the ported timeline and panel layout.
--
-- Pokes the field down to a single matching pair (as dbg_clear.lua does),
-- fires, then follows $098E -- the clear counter the original counts up at
-- 80:BC52 -- and shoots the frames the disassembly says matter: 60 (the
-- banner), 180 (the bonus card) and 300 (the end). $0844 is forced to a
-- two-digit seconds count so the two-digit SEC panel and the four-digit
-- PTS row are the ones on screen.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local GRID = 0x1D200
local COLOUR = 4
local SECONDS = tonumber(os.getenv("PB_SECONDS") or "47")

local f = assert(io.open(lib.OUT .. "clearcard.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "walk_us.State")
lib.wait(120)
for a = GRID, 0x1D340 - 1 do memory.write_u8(a, 0, "WRAM") end
memory.write_u8(GRID + 6, COLOUR, "WRAM")
memory.write_u8(GRID + 8, COLOUR, "WRAM")
-- Emptying the field is what the clear sequence keys on ($08A2 == 0 at
-- 80:BC39): $0990 goes to 1, the field scrolls away (80:D26F..D28C sets
-- it negative when it lands), and only then does $098E start counting.
memory.write_u16_le(0x08A2, 0, "WRAM")

local poked = false
local shots = { [1] = true, [59] = true, [60] = true, [61] = true,
	[120] = true, [179] = true, [180] = true, [181] = true,
	[185] = true, [240] = true, [299] = true, [300] = true }
for n = 1, 1500 do
	emu.frameadvance()
	local t = memory.read_u16_le(0x098E, "WRAM")
	if n % 20 == 0 then
		say(string.format("n=%4d count=%d $0990=%04x $098E=%04x", n,
			memory.read_u16_le(0x08A2, "WRAM"),
			memory.read_u16_le(0x0990, "WRAM"), t))
	end
	if t > 0 and t < 0x8000 then
		if not poked then
			memory.write_u16_le(0x0844, SECONDS, "WRAM")
			poked = true
		end
		if shots[t] then
			client.screenshot(string.format("%sclear_%03d.png",
				lib.OUT, t))
			say(string.format("t=%3d sec=%d score=%04x%04x", t,
				memory.read_u16_le(0x0844, "WRAM"),
				memory.read_u16_le(0x0958, "WRAM"),
				memory.read_u16_le(0x0954, "WRAM")))
		end
		if t == 185 then
			lib.dump("WRAM", lib.OUT .. "clear_shadow.bin",
				0x1E800, 0x800)
		end
		if t >= 300 then break end
	end
end
f:close()
client.exit()
