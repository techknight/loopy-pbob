-- fx35_bosseyes.lua: the boss's pupils are drawn over the body records,
-- not by them (docs/boss.md), and the observation captures suggest they
-- follow the player. Poke the aim $08BA across its range and shoot the
-- face each time, so the pupil offsets can be measured against it.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local AIM = 0x08BA

savestate.load(lib.OUT .. "post99_obs.State")
lib.wait(60)

local f = assert(io.open(lib.OUT .. "bosseyes.log", "w"))
for _, a in ipairs({ 0x00, 0x08, 0x10, 0x18, 0x20, 0x28, 0x30, 0x38, 0x40,
                     0x48, 0x50, 0x58, 0x60, 0x68, 0x70, 0x78 }) do
	memory.write_u16_le(AIM, a, "WRAM")
	lib.wait(3)
	client.screenshot(string.format("%seye_%02X.png", lib.OUT, a))
	f:write(string.format("aim %02X -> $08BA=%04X\n", a,
		memory.read_u16_le(AIM, "WRAM")))
end
f:close()
client.exit()
