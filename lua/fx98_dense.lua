-- fx98_dense.lua: screenshots of the original from power-on, nothing pressed,
-- every PB_STEP frames within PB_RANGES ("from-to,from-to"), to search for the
-- port shots in. PB_TAG names the output. Verification only.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local tag = os.getenv("PB_TAG") or "x"
local step = tonumber(os.getenv("PB_STEP") or "2")
local ranges, last = {}, 0
for a, b in string.gmatch(os.getenv("PB_RANGES") or "0-600", "(%d+)-(%d+)") do
	ranges[#ranges + 1] = { tonumber(a), tonumber(b) }
	last = math.max(last, tonumber(b))
end
local function wanted(n)
	for _, r in ipairs(ranges) do if n >= r[1] and n <= r[2] then return true end end
	return false
end
for n = 0, last do
	if n % step == 0 and wanted(n) then
		client.screenshot(lib.OUT .. string.format("dense/%s_%05d.png", tag, n))
	end
	emu.frameadvance()
end
client.exit()
