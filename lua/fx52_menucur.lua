-- fx52_menucur.lua: what the real menu puts in OAM (the mini-Bub cursor),
-- against which the port's pb_mn_cur_* is checked.
--
-- sub_0F84B8 builds the OAM shadow at $0112 (low table, 4 bytes per slot:
-- x, y, tile, attr) and $0312 (high table: x bit 8 + size, 2 bits a slot).
-- The menu calls it with $B6 = 0, so the cursor is slots 0 and 1. $04E2 is
-- the comp pointer the idle script last latched, $04E8 the tile/attr bias,
-- which sub_0FA47E sets to $3030 as it enters the menu -- so that write is
-- also how this script knows the menu is up. It must stop pressing Start
-- there: one press too many starts a round, and $04E2/$04E8 keep their menu
-- values into gameplay, which makes a late dump look plausible and be wrong.
--
-- Run: ./scripts/run-bizhawk.ps1 -Lua lua\fx52_menucur.lua -Rom "...JP.sfc" -Wait

local OUT = os.getenv("PB_BIZ_OUT") or "G:/LoopyPbob/loopy-pbob/lua/out/"

local function rd(a) return memory.read_u8(a, "WRAM") end
local function rdw(a) return memory.read_u16_le(a, "WRAM") end

local f = io.open(OUT .. "fx52_menucur.txt", "w")
local function say(s) console.log(s); f:write(s .. "\n") end

say("domains: " .. table.concat(memory.getmemorydomainlist(), ", "))

-- Mash Start only until the menu announces itself, then stop dead.
local entered = false
for _ = 1, 60 do
	if rdw(0x04E8) == 0x3030 then entered = true break end
	for _ = 1, 3 do joypad.set({ Start = true }, 1) emu.frameadvance() end
	for _ = 1, 40 do
		emu.frameadvance()
		if rdw(0x04E8) == 0x3030 then entered = true break end
	end
	if entered then break end
end
say("menu entered: " .. tostring(entered) .. " at frame " .. emu.framecount())

-- Let the capsule and cursor settle, but press nothing.
for _ = 1, 60 do emu.frameadvance() end
client.screenshot(OUT .. "fx52_menu.png")

local function dump(tag)
	say(string.format("%s frame %d  bias $04E8=%04X curx $0522=%04X comp $04E2=%04X item $04D8=%04X",
		tag, emu.framecount(), rdw(0x04E8), rdw(0x0522), rdw(0x04E2), rdw(0x04D8)))
	for slot = 0, 5 do
		local b = 0x0112 + slot * 4
		local ta = rdw(b + 2)
		local hi = rd(0x0312 + math.floor(slot / 4))
		local bits = (hi >> ((slot % 4) * 2)) & 3
		say(string.format("  OAM %d: x=%3d y=%3d tile|attr=%04X tile=%03X pal=%d pri=%d hf=%d vf=%d xhi=%d size=%d",
			slot, rd(b), rd(b + 1), ta, ta & 0x1FF, (ta >> 9) & 7,
			(ta >> 12) & 3, (ta >> 14) & 1, (ta >> 15) & 1,
			bits & 1, (bits >> 1) & 1))
	end
end

dump("rest")
-- The idle script blinks after 120 frames at rest; catch the other comps.
for i = 1, 6 do
	for _ = 1, 30 do emu.frameadvance() end
	dump("t+" .. (i * 30))
end

-- The raw high-table bytes: sub_0F84B8 only ever clears an x-high bit
-- there, so the 8x8/16x16 choice is whatever sub_0F80A6 filled from $B0.
for i = 0, 3 do
	say(string.format("  $0312+%d = %02X", i, rd(0x0312 + i)))
end

-- All of VRAM, because OBSEL = $03 puts the OBJ char base at byte $C000 --
-- well past the first half -- and the menu may drop art over the sheet.
local vram = {}
for i = 0, 0xFFFF do vram[#vram + 1] = string.format("%02x", memory.read_u8(i, "VRAM")) end
local vf = io.open(OUT .. "fx52_vram.hex", "w")
vf:write(table.concat(vram))
vf:close()

local ok, cg = pcall(function()
	local t = {}
	for i = 0, 255 do t[#t + 1] = string.format("%04x", memory.read_u16_le(i * 2, "CGRAM")) end
	return table.concat(t, " ")
end)
say("cgram: " .. (ok and cg or ("unavailable: " .. tostring(cg))))

say("fx52: done")
f:close()
client.exit()
