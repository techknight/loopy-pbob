-- fx32_bosspal.lua: sub_05F0EF swaps the palette shadow at $069A from
-- $88:F739 by the boss's HP ($0AAC: >=9, >=5, >=1, 0) and flashes a
-- fifth row while the hit timer $0AB4 runs. Poke each in turn and shoot
-- the screen, to see what it actually recolours.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

savestate.load(lib.OUT .. "boss_r99.State")
lib.wait(300)
client.screenshot(lib.OUT .. "bpal_entry.png")

for _, hp in ipairs({ 12, 8, 4, 0 }) do
	savestate.load(lib.OUT .. "boss_r99.State")
	lib.wait(300)
	memory.write_u16_le(0x0AAC, hp, "WRAM")
	memory.write_u16_le(0x0AB4, 1, "WRAM")   -- expires -> reloads by HP
	lib.wait(20)
	client.screenshot(string.format("%sbpal_hp%02d.png", lib.OUT, hp))
	lib.dump("WRAM", string.format("%sbpal_hp%02d_pal.bin", lib.OUT, hp),
		0x0600, 0x220)
end

-- And the flash itself.
savestate.load(lib.OUT .. "boss_r99.State")
lib.wait(300)
memory.write_u16_le(0x0AB4, 60, "WRAM")
lib.wait(6)
client.screenshot(lib.OUT .. "bpal_hit.png")
lib.dump("WRAM", lib.OUT .. "bpal_hit_pal.bin", 0x0600, 0x220)
client.exit()
