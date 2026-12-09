-- dbg_clear.lua: one instrumented clear attempt from walk_us.State.
-- Logs the bubble counter and pair cells every 10 frames, plus screenshots
-- every 60 frames, so the failing step is visible.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local GRID = 0x1D200
local COLOUR = tonumber(os.getenv("PB_COLOUR") or "4")

local f = assert(io.open(lib.OUT .. "dbg_clear.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "walk_us.State")
lib.wait(120)
for a = GRID, 0x1D340 - 1 do memory.write_u8(a, 0, "WRAM") end
memory.write_u8(GRID + 6, COLOUR, "WRAM")
memory.write_u8(GRID + 8, COLOUR, "WRAM")
memory.write_u16_le(0x08A2, 2, "WRAM")
say(string.format("poked colour %d; count=%d cell3=%d cell4=%d",
	COLOUR, memory.read_u16_le(0x08A2, "WRAM"),
	memory.read_u8(GRID + 6, "WRAM"), memory.read_u8(GRID + 8, "WRAM")))
lib.press("B", 4)
for n = 1, 900 do
	emu.frameadvance()
	if n % 10 == 0 then
		say(string.format("f=%3d count=%d cell3=%d cell4=%d playing=%d",
			n, memory.read_u16_le(0x08A2, "WRAM"),
			memory.read_u8(GRID + 6, "WRAM"),
			memory.read_u8(GRID + 8, "WRAM"),
			memory.read_u8(0x1FFB, "WRAM")))
	end
	if n % 60 == 0 then
		client.screenshot(string.format("%sdbg_%03d.png", lib.OUT, n))
	end
end
f:close()
client.exit()
