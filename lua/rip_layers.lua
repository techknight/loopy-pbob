-- rip_layers.lua: layer-isolated screenshots of the in-play screen
-- (Snes9x: snes.setlayer_bg_N / setlayer_obj_N). One image per layer plus
-- the composite -- ground truth for per-BG reconstruction.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function in_game() return memory.read_u8(0x920E, "WRAM") == 1 end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end

local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end
while not playing() do emu.frameadvance() end
lib.wait(130)

local function setlayers(b1, b2, b3, b4, obj)
	snes.setlayer_bg_1(b1)
	snes.setlayer_bg_2(b2)
	snes.setlayer_bg_3(b3)
	snes.setlayer_bg_4(b4)
	snes.setlayer_obj_1(obj)
	snes.setlayer_obj_2(obj)
	snes.setlayer_obj_3(obj)
	snes.setlayer_obj_4(obj)
end

local shots = {
	{ "all", true, true, true, true, true },
	{ "bg1", true, false, false, false, false },
	{ "bg2", false, true, false, false, false },
	{ "bg3", false, false, true, false, false },
	{ "bg4", false, false, false, true, false },
	{ "obj", false, false, false, false, true },
}
for _, s in ipairs(shots) do
	setlayers(s[2], s[3], s[4], s[5], s[6])
	lib.wait(4)
	client.screenshot(lib.OUT .. "layer_" .. s[1] .. ".png")
end
setlayers(true, true, true, true, true)
console.log("rip_layers: done")
client.exit()
