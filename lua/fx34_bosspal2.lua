-- fx34_bosspal2.lua: fx32 again, on the round-100 state this time.
--
-- boss_r99.State is round 99, not the fight, so nothing there ran the
-- boss tick at all. sub_05EF79 (gated on $0AAA) runs the fall, the
-- animation script, the OAM build and sub_05F0EF's palette swap every
-- frame of the real fight; 80:A1D1 sets $0AB4 to -5 on a hit, so the
-- flash row wants a NEGATIVE poke, not a positive one.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local STATE = "post99_obs.State"

local function shot(tag)
	client.screenshot(string.format("%sbp2_%s.png", lib.OUT, tag))
	lib.dump("WRAM", string.format("%sbp2_%s_pal.bin", lib.OUT, tag),
		0x0600, 0x220)
end

savestate.load(lib.OUT .. STATE)
lib.wait(60)
shot("base")

for _, hp in ipairs({ 12, 8, 4, 1 }) do
	savestate.load(lib.OUT .. STATE)
	lib.wait(60)
	memory.write_u16_le(0x0AAC, hp, "WRAM")
	memory.write_u16_le(0x0AB4, 1, "WRAM")   -- expires this frame -> HP row
	lib.wait(4)
	shot(string.format("hp%02d", hp))
end

savestate.load(lib.OUT .. STATE)
lib.wait(60)
memory.write_u16_le(0x0AB4, 0xFFFB, "WRAM")  -- what a hit writes
lib.wait(2)
shot("flash")
client.exit()
