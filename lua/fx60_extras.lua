-- fx60_extras.lua: does the original ever render the lose extras?
--
-- 80:E464 draws two more 8x8 pieces while $0906 is set and the A frame
-- is 16..19 ($BA = frame - 15, table $E96C). Reading slot 18 alone
-- found them never written, which is either true or a mis-decode of
-- where they land, so this dumps the WHOLE OAM shadow ($0112..$0512)
-- at one A frame inside the window and one outside, and diffs.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "extras.log", "w"))

local function shadow()
	local t = {}
	for i = 0, 255 do t[i] = rd(0x0112 + i * 4) end
	return t
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(30)

wr(0x0906, 0xFFFF)
wr(0x092C, 0xEA16) wr(0x090C, 0xEA16)
wr(0x091C, 0xEA5A) wr(0x0908, 0xEA5A)
wr(0x0930, 0) wr(0x0920, 0)
wr(0x0934, 1) wr(0x0938, 1)
wr(0x0924, 1) wr(0x0928, 1) wr(0x0910, 1)

-- Freeze channel A on one frame at a time and read the whole shadow.
local snaps = {}
for _, af in ipairs({ 12, 16, 17, 18, 19 }) do
	for _ = 1, 4 do
		wr(0x0928, af) wr(0x0924, 30000)
		wr(0x0938, 14) wr(0x0934, 30000)
		emu.frameadvance()
	end
	snaps[af] = shadow()
	f:write(string.format("[a%d] $0906=%04X $0928=%d\n", af, rd(0x0906), rd(0x0928)))
end

for _, af in ipairs({ 16, 17, 18, 19 }) do
	local n = 0
	for i = 0, 255 do
		if snaps[af][i] ~= snaps[12][i] then
			f:write(string.format("  a%d entry %d (slot %d.%d $%04X): a12 %04X -> %04X\n",
			                      af, i, i // 4, i % 4, 0x0112 + i * 4,
			                      snaps[12][i], snaps[af][i]))
			n = n + 1
		end
	end
	f:write(string.format("  a%d: %d entries differ from a12\n", af, n))
end
f:close()
console.log("fx60: done")
client.exit()
