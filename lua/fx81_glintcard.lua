-- fx81_glintcard.lua: does the idle bubble glint (sub_00FEBE, an OBJ
-- at priority 3) show OVER the ROUND card (a BG2 panel) on the original?
--
-- Round 1's bubbles stop above the card, so clear rounds 1 and 2 with
-- fx19's colour trick and watch the intros of rounds 2 and 3, whose
-- layouts reach the card's rows. While $098C is in 1..$78 (the card is
-- up) every frame is screenshotted and the glint's slot logged: $09D4
-- (its frame list index; $80:FE3D says frames 0 and 2 are the visible
-- ones), $09D8 (timer), $09E0 (the grid index = row * 16 + col * 2).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID, COUNT = 0x1D200, 0x08A2
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function count() return rd(COUNT) end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end

local log = assert(io.open(lib.OUT .. "glintcard.log", "w"))
local function say(s)
	log:write(s .. "\n")
	log:flush()
	console.log(s)
end

-- fx19_themes.lua's try_clear, verbatim.
local function try_clear(state, colour)
	savestate.load(state)
	lib.wait(120)
	for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
	memory.write_u8(GRID + 6, colour, "WRAM")
	memory.write_u8(GRID + 8, colour, "WRAM")
	memory.write_u16_le(COUNT, 2, "WRAM")
	memory.write_u8(0x08D2, 9, "WRAM")
	lib.press("B", 4)
	local popped = false
	local stable3 = 0
	for _ = 1, 600 do
		emu.frameadvance()
		local c = count()
		if c == 0 then popped = true break end
		if c > 3 then return true end
		if c == 3 then
			stable3 = stable3 + 1
			if stable3 > 300 then return false end
		else
			stable3 = 0
		end
	end
	if not popped then return false end
	for _ = 1, 3000 do
		emu.frameadvance()
		if count() > 3 then return true end
	end
	return false
end

local function capture_card(tag)
	local n = 0
	for _ = 1, 1500 do
		local ic = rd(0x098C)
		if ic >= 1 and ic <= 0x78 then
			local d4, d8, e0 = rd(0x09D4), rd(0x09D8), rd(0x09E0)
			say(string.format("%s f%03d 098C=%02X 09D4=%d 09D8=%d 09E0=%04X row=%d col=%d vis=%d",
			                  tag, n, ic, d4, d8, e0,
			                  math.floor(e0 / 16), math.floor((e0 % 16) / 2),
			                  (d4 == 0 or d4 == 2) and 1 or 0))
			client.screenshot(string.format("%sglintcard_%s_%03d.png", lib.OUT, tag, n))
			n = n + 1
		elseif n > 0 and ic == 0 then
			break
		end
		emu.frameadvance()
	end
	say(tag .. ": " .. n .. " card frames")
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
local STATE = lib.OUT .. "glintcard.State"
for round = 1, 2 do
	local g = 0
	while not playing() and g < 3000 do
		emu.frameadvance()
		g = g + 1
	end
	lib.wait(60)
	savestate.save(STATE)
	local cleared = false
	for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
		if try_clear(STATE, colour) then cleared = true break end
	end
	if not cleared then
		say("clear failed at round " .. round)
		break
	end
	capture_card("r" .. (round + 1))
end
say("fx81 done")
log:close()
client.exit()
