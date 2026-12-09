-- fx40_ed0oam.lua: what the ending's opening scene actually puts in OAM.
--
-- sub_0F84B8 writes a shadow at $0112 (four bytes per sprite: x, y, tile,
-- attr) and one high-table byte per four sprites at $0312, and the size
-- bit in there decides whether a record is an 8x8 twinkle or a 16x16
-- character. Dump both, plus the hardware OAM if the core exposes it, at
-- a few frames of stage 0.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local STAGE, TICK, FALL = 0x04D4, 0x04D2, 0x04DC
local SHADOW, HIGH = 0x0112, 0x0312

local f = assert(io.open(lib.OUT .. "ed0oam.log", "w"))
local function u16(a) return memory.read_u16_le(a, "WRAM") end

savestate.load(lib.OUT .. "post99.State")
lib.wait(30)
memory.write_u16_le(0x08A2, 0, "WRAM")
memory.write_u16_le(0x08A4, 0, "WRAM")

local function dump(tag)
	f:write(string.format("%s: stage %d tick %d $04DC %d\n", tag,
		u16(STAGE), u16(TICK), u16(FALL)))
	for s = 0x20, 0x27 do
		local a = SHADOW + s * 4
		f:write(string.format("  spr %02X  x=%3d y=%3d tile=%02X "
			.. "attr=%02X\n", s,
			memory.read_u8(a, "WRAM"), memory.read_u8(a + 1, "WRAM"),
			memory.read_u8(a + 2, "WRAM"),
			memory.read_u8(a + 3, "WRAM")))
	end
	for b = 0, 7 do
		f:write(string.format("  high[%d] = %02X\n", b,
			memory.read_u8(HIGH + b, "WRAM")))
	end
	f:flush()
	client.screenshot(string.format("%sed0_%s.png", lib.OUT, tag))
end

for n = 0, 1400 do
	if n == 900 or n == 1100 or n == 1290 then
		dump(tostring(n))
		if n == 1290 then lib.dump_gfx_state("ed0") end
	end
	emu.frameadvance()
end
f:close()
client.exit()
