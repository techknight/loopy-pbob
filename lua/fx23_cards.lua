-- fx23_cards.lua: capture the in-play BG2 panels -- ROUND card (all
-- ten digits via rounds 1-10), ROUND CLEAR and GAME OVER -- by
-- poke-winning through rounds (fx16's trick) and dumping the BG2 map
-- region through every transition.
local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200
local COUNT = 0x08A2
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end
local function count() return memory.read_u16_le(COUNT, "WRAM") end

local snap = 0
local function probe(tag)
	local f = assert(io.open(string.format("%scardw_%s_%03d.bin",
	                                       lib.OUT, tag, snap), "wb"))
	f:write(memory.read_bytes_as_binary_string(0xB000, 0x700, "VRAM"))
	f:close()
	client.screenshot(string.format("%scardw_%s_%03d.png",
	                                lib.OUT, tag, snap))
	snap = snap + 1
end

savestate.load(lib.OUT .. "menu_us_p0.State")
lib.wait(10)
lib.press("A", 2)
lib.wait(40)
lib.press("A", 2)
for i = 1, 8 do
	lib.wait(20)
	probe("r1")
end

local STATE = lib.OUT .. "cardwalk.State"
for round = 1, 10 do
	-- Truly in-play: the grid is populated and stable for 30 frames.
	local stable = 0
	for i = 1, 1200 do
		emu.frameadvance()
		if playing() and count() >= 8 then
			stable = stable + 1
			if stable >= 30 then break end
		else
			stable = 0
		end
	end
	lib.wait(90)
	savestate.save(STATE)
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
		savestate.load(STATE)
		lib.wait(30)
		for a = GRID, GRID + 0x140 - 1 do
			memory.write_u8(a, 0, "WRAM")
		end
		memory.write_u8(GRID + 6, colour, "WRAM")
		memory.write_u8(GRID + 8, colour, "WRAM")
		memory.write_u16_le(COUNT, 2, "WRAM")
		memory.write_u8(0x08D2, 9, "WRAM")
		lib.press("B", 4)
		local ok = false
		for i = 1, 400 do
			emu.frameadvance()
			if count() == 0 then ok = true break end
		end
		if ok then cleared = true break end
	end
	if not cleared then
		console.log("fx23: stuck at round " .. round)
		break
	end
	console.log("fx23: cleared round " .. round)
	for i = 1, 20 do
		lib.wait(15)
		probe("t" .. round)
	end
end

-- GAME OVER: stack a full column under the launcher, then fire into it.
for i = 1, 600 do
	emu.frameadvance()
	if playing() then break end
end
lib.wait(30)
for r = 0, 12 do
	memory.write_u8(GRID + r * 0x10 + 6, 1 + (r % 4), "WRAM")
end
memory.write_u16_le(COUNT, 13, "WRAM")
lib.press("B", 4)
for i = 1, 60 do
	lib.wait(8)
	probe("over")
end
console.log("fx23 done")
client.exit()
