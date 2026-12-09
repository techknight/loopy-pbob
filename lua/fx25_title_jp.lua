-- fx25_title_jp.lua: plain title-screen shots from the JP ROM, so the
-- port's JP title has a reference to correlate against. The repo only
-- had the gfx_*_bsnes_title.png pair,
-- which are not title screenshots at all.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

lib.wait(200)
for n = 1, 24 do
	lib.wait(60)
	client.screenshot(string.format("%stitle_jp_%02d.png", lib.OUT, n))
end
client.exit()
