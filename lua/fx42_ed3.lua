-- fx42_ed3.lua: the ending's bubble-machine scene (sub_0FCDD1, stage 3).
--
-- The scene draws from six places at once -- static scenery one-shot to
-- BG1, a block and the launcher wheel into the BG2 shadow every frame,
-- eleven sprites whose art is re-uploaded per rotation step, the
-- machine's own lists, a fired bubble and eight falling ones -- so dump
-- the OAM shadow, the size table and both map shadows at a few frames
-- and let that settle what goes where.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local STAGE, TICK = 0x04D4, 0x04D2
local f = assert(io.open(lib.OUT .. "ed3.log", "w"))
local function u16(a) return memory.read_u16_le(a, "WRAM") end

savestate.load(lib.OUT .. "post99.State")
lib.wait(30)
memory.write_u16_le(0x08A2, 0, "WRAM")
memory.write_u16_le(0x08A4, 0, "WRAM")

local function dump(tag)
	f:write(string.format("%s: stage %d tick %d  $04DC %04X $04E0 %04X "
		.. "$04E4 %04X $04E8 %04X $04EC %04X\n", tag, u16(STAGE),
		u16(TICK), u16(0x04DC), u16(0x04E0), u16(0x04E4), u16(0x04E8),
		u16(0x04EC)))
	f:write("  high")
	for b = 0, 19 do
		f:write(string.format(" %02X", memory.read_u8(0x312 + b, "WRAM")))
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
	-- BG2's map shadow, and BG1's map straight out of VRAM.
	f:write("  BG2 shadow rows:\n")
	for r = 0, 27 do
		local line, any = "", false
		for c = 0, 31 do
			local v = memory.read_u16_le(0x1B000 + (r * 32 + c) * 2,
				"WRAM")
			line = line .. (v == 0 and "." or "#")
			if v ~= 0 then any = true end
		end
		if any then f:write(string.format("   r%2d %s\n", r, line)) end
	end
	f:flush()
	client.screenshot(string.format("%sed3_%s.png", lib.OUT, tag))
end

for n = 0, 4400 do
	if n == 4140 or n == 4300 then
		dump(tostring(n))
		if n == 4140 then lib.dump_gfx_state("ed3") end
	end
	emu.frameadvance()
end
f:close()
client.exit()
