-- fx65_endballs.lua: what happens to the launcher's two balls at a
-- round end.
--
-- sub_00F416 walks the GRID only -- $09EC picks between clearing a cell
-- (with a pop) and setting bit 15 on it, which is the grey flag the
-- canvas painter reads. It never touches the loaded or on-deck ball,
-- yet both go grey on screen. This logs their colour words ($0862 slot,
-- $086E on deck), their positions ($085A/$085E) and OAM group 16 (OAM
-- 64/65) either side of a real game over, so the mechanism can be read
-- off rather than guessed.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end

local f = assert(io.open(lib.OUT .. "endballs.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function snap(tag)
	local t = {}
	for k = 0, 3 do
		local o = 0x0112 + 16 * 16 + k * 4
		t[#t + 1] = string.format("%04X/%04X", rd(o), rd(o + 2))
	end
	say(string.format("[%s] slot=%04X deck=%04X x=%04X y=%04X 0852=%04X | g16 %s",
	                  tag, rd(0x0862), rd(0x086E), rd(0x085A), rd(0x085E),
	                  rd(0x0852), table.concat(t, " ")))
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(60)
snap("play")

local guard = 0
while rd(0x0906) == 0 and guard < 4000 do
	if guard % 90 == 0 then
		wr(0x08D2, 1)
		joypad.set({ B = true }, 1)
	end
	emu.frameadvance()
	guard = guard + 1
end
snap("over+0")
for i = 1, 90 do
	emu.frameadvance()
	if i % 10 == 0 then snap("over+" .. i) end
end
f:close()
console.log("fx65: done")
client.exit()
