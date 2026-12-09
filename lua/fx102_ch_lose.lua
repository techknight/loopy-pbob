-- fx102_ch_lose.lua: the JP original's CHALLENGE loss. The field is poked full to
-- the deadline with no groups, a shot lands, and the screen after it is logged
-- with shots. A poke test of one code path, to see a heading.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local f = assert(io.open(lib.OUT .. "ch_lose.log", "w"))
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
for _ = 1, 2 do lib.press("Down", 4) lib.wait(16) end
lib.press("Start", 4)
while not (rd(0x0A48) ~= 0 and rd(0x098C) > 0) do emu.frameadvance() end
while rd(0x098C) > 0 or rd(0x0AEC) > 0 do emu.frameadvance() end
while rd(0x0852) ~= 0 do emu.frameadvance() end
for row = 0, 12 do
	for col = 0, 7 do
		memory.write_u16_le(0x1D200 + row * 16 + col * 2, (row * 2 + col) % 8 + 1, "WRAM")
	end
end
memory.write_u16_le(0x08A2, 100, "WRAM")
lib.press("B", 2)
local n = 0
for i = 1, 1800 do
	emu.frameadvance()
	if i % 60 == 0 then
		f:write(string.format("%d 0852=%d 04DC=%d 04DA=%d\n", i, rd(0x0852), rd(0x04DC), rd(0x04DA)))
		n = n + 1
		client.screenshot(lib.OUT .. string.format("ch_lose_%02d.png", n))
	end
end
f:close()
client.exit()
