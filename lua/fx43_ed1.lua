-- fx43_ed1.lua: the ending's treasure scene (sub_0FD4D8, stage 1).
--
-- The longest stage and the busiest: a chest on one layer, a starfield
-- on another, CONGRATULATIONS arriving on a third as $0364 winds down,
-- a fifteen-sprite wave, ten objects drawn twice over and two character
-- channels. Dump the three maps, the OAM and the variables at four
-- points so the port can be built against what is actually there.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "ed1.log", "w"))
local function u16(a) return memory.read_u16_le(a, "WRAM") end

savestate.load(lib.OUT .. "post99.State")
lib.wait(30)
memory.write_u16_le(0x08A2, 0, "WRAM")
memory.write_u16_le(0x08A4, 0, "WRAM")

local function rows(tag, name, addr, domain)
	f:write(string.format("%s %s:\n", tag, name))
	for r = 0, 27 do
		local line, any = "", false
		for c = 0, 31 do
			local v = memory.read_u16_le(addr + (r * 32 + c) * 2,
				domain)
			line = line .. (v == 0 and "." or "#")
			if v ~= 0 then any = true end
		end
		if any then f:write(string.format("  r%2d %s\n", r, line)) end
	end
end

local function dump(tag)
	f:write(string.format("%s: stage %d tick %d  $0364 %04X $04F0 %04X "
		.. "$04DC %04X $04E4 %04X $04E6 %04X\n", tag, u16(0x04D4),
		u16(0x04D2), u16(0x0364), u16(0x04F0), u16(0x04DC),
		u16(0x04E4), u16(0x04E6)))
	f:write("  high")
	for b = 0, 23 do
		f:write(string.format(" %02X", memory.read_u8(0x312 + b, "WRAM")))
	end
	f:write("\n  objects:")
	for i = 0, 9 do
		f:write(string.format(" [%d %d %d %d]",
			u16(0x055A + i * 8), u16(0x055C + i * 8),
			u16(0x055E + i * 8), u16(0x0560 + i * 8)))
	end
	f:write("\n")
	for s = 0, 79 do
		local a = 0x112 + s * 4
		local y = memory.read_u8(a + 1, "WRAM")
		if y < 224 then
			f:write(string.format("  spr %2d x=%3d y=%3d tile=%02X "
				.. "attr=%02X\n", s, memory.read_u8(a, "WRAM"), y,
				memory.read_u8(a + 2, "WRAM"),
				memory.read_u8(a + 3, "WRAM")))
		end
	end
	rows(tag, "BG1 (VRAM 5000)", 0xA000, "VRAM")
	rows(tag, "BG2 (VRAM 5800)", 0xB000, "VRAM")
	rows(tag, "BG3 (VRAM 5C00)", 0xB800, "VRAM")
	f:flush()
	client.screenshot(string.format("%sed1_%s.png", lib.OUT, tag))
end

for n = 0, 3300 do
	if n == 1450 or n == 1800 or n == 2400 or n == 3100 then
		dump(tostring(n))
		if n == 2400 then lib.dump_gfx_state("ed1") end
	end
	emu.frameadvance()
end
f:close()
client.exit()
