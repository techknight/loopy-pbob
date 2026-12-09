-- fx20_title.lua: measure the title screen's motion.
--
-- Hard-reset, let the boot flow reach the title on its own (no input,
-- so nothing advances past it), logging a screenshot every 100 frames
-- to find where the title appears; then capture densely (every 4
-- frames) for the scroll vector and sprite animation frames.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

client.reboot_core()
for i = 1, 1200 do
	emu.frameadvance()
	if i % 100 == 0 then
		client.screenshot(string.format("%sboot_%04d.png", lib.OUT, i))
	end
end
for i = 1, 100 do
	client.screenshot(string.format("%stitle_t%03d.png", lib.OUT, i))
	lib.wait(4)
end
lib.dump("VRAM", lib.OUT .. "title_anim_vram.bin")
console.log("fx20 done")
client.exit()
