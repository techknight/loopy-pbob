-- rip_title.lua: capture the boot/title sequence with frequent screenshots.
-- PB_TAG names the outputs (title_<tag>_NN.png every 60 frames for ~30 s,
-- pressing Start halfway through to reach the title if a logo lingers).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local TAG = os.getenv("PB_TAG") or "rom"

for i = 1, 30 do
	lib.wait(60)
	client.screenshot(string.format("%stitle_%s_%02d.png", lib.OUT, TAG, i))
	-- A single Start at ~12 s skips a lingering logo/attract without
	-- entering the menus before we have seen the title itself.
	if i == 12 then lib.press("Start", 4) end
end

client.exit()
