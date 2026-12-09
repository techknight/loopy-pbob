-- fx28_ceilvram.lua: dump VRAM/CGRAM alongside the map after three forced
-- ceiling drops, so the strip's own chars can be rendered and told apart
-- from what the ball canvas paints.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200

savestate.load(lib.OUT .. "walk_us.State")
lib.wait(120)

for d = 1, 3 do
	for r = 6, 15 do
		for c = 0, 7 do
			memory.write_u16_le(GRID + r * 0x10 + c * 2, 0, "WRAM")
		end
	end
	memory.write_u16_le(0x08D2, 1, "WRAM")
	lib.press("B", 4)
	lib.wait(240)
end

client.screenshot(lib.OUT .. "ceilv.png")
lib.dump("WRAM", lib.OUT .. "ceilv_map.bin", 0x1B000, 0x600)
lib.dump("VRAM", lib.OUT .. "ceilv_vram.bin")
if lib.has_domain("CGRAM") then
	lib.dump("CGRAM", lib.OUT .. "ceilv_cgram.bin")
end
client.exit()
