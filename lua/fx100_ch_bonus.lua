-- fx100_ch_bonus.lua: CHALLENGE in the original, its field emptied by a poke as
-- each shot lands ($7FD200 zeroed, $08A2 = 1), to log the SPECIAL BONUS of
-- 80:A639. A poke test of one code path, to confirm a reading.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local f = assert(io.open(lib.OUT .. "ch_bonus.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end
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
say(string.format("in play 0A48=%d 08D2=%d", rd(0x0A48), rd(0x08D2)))
for clear = 1, 4 do
	while rd(0x0852) ~= 0 do emu.frameadvance() end
	local before = string.format("%04X%04X", rd(0x0958), rd(0x0954))
	lib.press("B", 2)
	while rd(0x0852) < 3 do emu.frameadvance() end
	for i = 0, 0x1FF do memory.write_u8(0x1D200 + i, 0, "WRAM") end
	memory.write_u16_le(0x08A2, 1, "WRAM")
	say(string.format("clear %d before=%s 0A60=%d 08D2=%d", clear, before, rd(0x0A60), rd(0x08D2)))
	local shot = false
	for n = 0, 400 do
		lib.wait(1)
		if rd(0x0852) == 15 and rd(0x0896) == 40 and not shot then
			shot = true
			client.screenshot(lib.OUT .. string.format("ch_bonus_%d.png", clear))
			say(string.format("  panel n=%d score=%04X%04X 0A60=%d 0896=%d", n, rd(0x0958), rd(0x0954), rd(0x0A60), rd(0x0896)))
		end
		if shot and rd(0x0852) == 0 then
			say(string.format("  done n=%d score=%04X%04X 08D2=%d 08A2=%d", n, rd(0x0958), rd(0x0954), rd(0x08D2), rd(0x08A2)))
			break
		end
	end
end
f:close()
client.exit()
