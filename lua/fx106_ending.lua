-- fx106_ending.lua: an ending of the original from post99.State, a screenshot every
-- PB_STEP frames, for a frame comparison with SCENE=edlong, edmid or edshort. PB_ED
-- picks the form by its two words, $0B04 the credits and $0B06 the flag: long has
-- four credits or more, mid fewer with the flag, short neither (8F:C019, 8F:C0BD).
-- As fx39_ending.lua does, it forces the field clear to walk into it. Verification.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function wr(a, v) memory.write_u16_le(a, v, "WRAM") end
local form = os.getenv("PB_ED") or "long"
local tag = os.getenv("PB_TAG") or ("ed" .. form)
local step = tonumber(os.getenv("PB_STEP") or "4")
local total = tonumber(os.getenv("PB_FRAMES") or "10800")
-- PB_SHOTFROM: no screenshots before this frame, so a stretch late in the
-- form can be taken at every frame without the ones before it.
local shotfrom = tonumber(os.getenv("PB_SHOTFROM") or "481")
-- PB_DIVAT/PB_DIV: on entering stage PB_DIVAT, set $0334 (the free-running
-- counter the stages' phases ride on) to PB_DIV, the port's ed.div there --
-- which EdBuild() zeroes and pb_ed_stage_len sums -- so the two run in phase.
local divat = tonumber(os.getenv("PB_DIVAT") or "-1")
local div = tonumber(os.getenv("PB_DIV") or "0")
local f = assert(io.open(lib.OUT .. "ending_" .. tag .. ".log", "w"))

savestate.load(lib.OUT .. "post99.State")
lib.wait(30)
if form == "long" then
	wr(0x0B04, 9)
	wr(0x0B06, 1)
elseif form == "mid" then
	wr(0x0B04, 0)
	wr(0x0B06, 1)
else
	wr(0x0B04, 0)
	wr(0x0B06, 0)
end
wr(0x08A2, 0)
wr(0x08A4, 0)
local last = -1
for n = 0, total do
	local st = rd(0x04D4)
	if n > 500 and st ~= last then
		f:write(string.format("frame %5d stage %d tick %d 0334=%d\n", n, st, rd(0x04D2), rd(0x0334)))
		f:flush()
		last = st
	end
	-- Stage 0 is entered from tick 0xFFFF, not from a stage change.
	if divat >= 0 and n > 501 and st == divat and rd(0x04D2) == 0 then
		wr(0x0334, div)
		divat = -1
	end
	if n % 40 == 0 and st == 1 then
		f:write(string.format("f%5d tick %d 0366=%d 0364=%d\n", n, rd(0x04D2), rd(0x0366), rd(0x0364)))
	end
	if n >= shotfrom and step > 0 and n % step == 0 then
		client.screenshot(lib.OUT .. string.format("dense/%s_%05d.png", tag, n))
	end
	emu.frameadvance()
end
f:close()
client.exit()
