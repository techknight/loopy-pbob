-- fx41_ed8.lua: the ending's last stage (sub_0FE3AB, the closing book).
--
-- The book is a BG1 map animation -- sub_0FE35B clears $7FB000 and blits
-- one of four blocks from a script -- while GOOD NIGHT is a second block
-- written once at tick 0 and only faded up at tick 0x258. Since every
-- script step clears the whole shadow, dump it at three points and see
-- what actually survives.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local STAGE, TICK = 0x04D4, 0x04D2
local f = assert(io.open(lib.OUT .. "ed8.log", "w"))
local function u16(a) return memory.read_u16_le(a, "WRAM") end

savestate.load(lib.OUT .. "post99.State")
lib.wait(30)
memory.write_u16_le(0x08A2, 0, "WRAM")
memory.write_u16_le(0x08A4, 0, "WRAM")

-- Every nonzero cell of the BG1 map shadow at $7FB000, by row.
local function rows(tag)
	f:write(string.format("%s: stage %d tick %d\n", tag, u16(STAGE),
		u16(TICK)))
	for r = 0, 27 do
		local line, any = "", false
		for c = 0, 31 do
			local v = memory.read_u16_le(0x1B000 + (r * 32 + c) * 2,
				"WRAM")
			line = line .. (v == 0 and "." or "#")
			if v ~= 0 then any = true end
		end
		if any then
			f:write(string.format("  r%2d %s\n", r, line))
		end
	end
	f:flush()
	client.screenshot(string.format("%sed8_%s.png", lib.OUT, tag))
end

-- The other map shadow, $7E2000 (BG3), and the whole machine state at
-- the end so the text's real home can be found.
local function rows3(tag)
	f:write(string.format("%s BG3:\n", tag))
	for r = 0, 27 do
		local line, any = "", false
		for c = 0, 31 do
			local v = memory.read_u16_le(0x2000 + (r * 32 + c) * 2,
				"WRAM")
			line = line .. (v == 0 and "." or "#")
			if v ~= 0 then any = true end
		end
		if any then
			f:write(string.format("  r%2d %s\n", r, line))
		end
	end
	f:flush()
end

-- The OAM shadow and the high table that decides each sprite's size.
local function oam(tag)
	f:write(string.format("%s OAM: high %02X %02X %02X %02X\n", tag,
		memory.read_u8(0x312, "WRAM"), memory.read_u8(0x313, "WRAM"),
		memory.read_u8(0x314, "WRAM"), memory.read_u8(0x315, "WRAM")))
	for s = 0, 15 do
		local a = 0x112 + s * 4
		local y = memory.read_u8(a + 1, "WRAM")
		if y < 224 then
			f:write(string.format("  spr %2d x=%3d y=%3d tile=%02X "
				.. "attr=%02X\n", s, memory.read_u8(a, "WRAM"), y,
				memory.read_u8(a + 2, "WRAM"),
				memory.read_u8(a + 3, "WRAM")))
		end
	end
	f:flush()
end

for n = 0, 9700 do
	if n == 8560 or n == 8700 or n == 9100 or n == 9600 then
		rows(tostring(n))
		rows3(tostring(n))
	end
	if n == 8660 or n == 8820 or n == 9040 then
		oam(tostring(n))
		client.screenshot(string.format("%sed8_%d.png", lib.OUT, n))
	end
	if n == 9600 then lib.dump_gfx_state("ed8") end
	emu.frameadvance()
end
f:close()
client.exit()
