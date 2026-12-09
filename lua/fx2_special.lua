-- fx2_special.lua: what actually sets a special orb off?
--
-- No compress/repaint games this time: poked cells are invisible on the
-- stale BG but fully real to collision, and the straight unaimed shot
-- reliably lands at cols 3/4. Two phases, all outcomes measured from
-- grid dumps + the bubble counter (results appended to fx2_<tag>.log):
--
--   A (touch): orbs at (2,3) and (2,4) directly in the straight shot's
--     path. If contact alone triggers, the after-grid shows it.
--   B (pop-adjacent): orb at (2,2), same-colour pair at (2,3)/(2,4).
--     Reload + retry per colour until the random shot matches the pair
--     (count drops), then see whether the pop set the orb off.
--
-- Env: PB_CODE (default 9), PB_TAG.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local CODE = tonumber(os.getenv("PB_CODE")) or 9
local TAG = os.getenv("PB_TAG") or ("c" .. CODE)

local GRID = 0x1D200
local COUNT = 0x08A2
local COMPRESS = 0x08D2

local logf = assert(io.open(lib.OUT .. "fx2_" .. TAG .. ".log", "w"))
local function log(s)
	logf:write(s .. "\n")
	logf:flush()
	console.log(s)
end

local function cell(r, c)
	return GRID + (r // 2) * 0x20 + (r % 2) * 0x10 + c * 2
end

local function dump_grid(name)
	local g = assert(io.open(lib.OUT .. name, "wb"))
	g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
	g:close()
end

local function count()
	return memory.read_u16_le(COUNT, "WRAM")
end

local function base_layout()
	for a = GRID, GRID + 0x140 - 1 do memory.write_u8(a, 0, "WRAM") end
	for c = 0, 7 do memory.write_u8(cell(0, c), 8, "WRAM") end
	for c = 0, 6 do memory.write_u8(cell(1, c), 5, "WRAM") end
	memory.write_u8(COMPRESS, 9, "WRAM")
end

-- Phase A: touch.
savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
base_layout()
memory.write_u8(cell(2, 3), CODE, "WRAM")
memory.write_u8(cell(2, 4), CODE, "WRAM")
memory.write_u16_le(COUNT, 17, "WRAM")
dump_grid("fx2_" .. TAG .. "_A_before.bin")
log(string.format("A: count before %d", count()))
lib.press("B", 4)
for i = 1, 5 do
	lib.wait(24)
	client.screenshot(string.format("%sfx2_%s_A_t%d.png", lib.OUT, TAG, i))
end
lib.wait(300)
dump_grid("fx2_" .. TAG .. "_A_after.bin")
client.screenshot(lib.OUT .. "fx2_" .. TAG .. "_A_after.png")
log(string.format("A: count after %d", count()))

-- Phase B: pop next to the orb.
for _, colour in ipairs({ 2, 3, 4, 7, 1, 5, 6, 8 }) do
	savestate.load(lib.OUT .. "level1.State")
	lib.wait(130)
	base_layout()
	memory.write_u8(cell(2, 2), CODE, "WRAM")
	memory.write_u8(cell(2, 3), colour, "WRAM")
	memory.write_u8(cell(2, 4), colour, "WRAM")
	memory.write_u16_le(COUNT, 18, "WRAM")
	local before = count()
	lib.press("B", 4)
	lib.wait(360)
	local after = count()
	log(string.format("B colour %d: count %d -> %d", colour, before, after))
	if after < before then
		dump_grid(string.format("fx2_%s_B_%d_after.bin", TAG, colour))
		client.screenshot(string.format("%sfx2_%s_B_%d_after.png", lib.OUT,
		                                TAG, colour))
		log(string.format("B: pop with colour %d", colour))
		break
	end
end

log("fx2 done, code " .. CODE)
logf:close()
client.exit()
