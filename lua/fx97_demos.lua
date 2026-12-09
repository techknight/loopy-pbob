-- fx97_demos.lua: every attract demo in the original, from power-on, nothing
-- pressed. Logs each change of the bubble count $08A2, the score $0954/$0958
-- and the shot state $0852, with the frame counted from $0A6E changing, to
-- compare the port replay. PB_TAG names the output. Verification only.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local tag = os.getenv("PB_TAG") or "x"
local f = assert(io.open(lib.OUT .. "demos_" .. tag .. ".log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end
local cur, fr, last, seen, total = -1, 0, "", 0, 0
lib.wait(120)
while total < 70000 do
	local d = rd(0x0A6E)
	if d ~= cur then
		cur, fr, last = d, 0, ""
		say(string.format("demo %d at %d 0A70=%04X 0992=%d", d, total, rd(0x0A70), rd(0x0992)))
		if d == 5 then seen = 1 end
		if d == 1 and seen == 1 then break end
	end
	if d ~= 0 and fr < 1900 then
		local s = string.format("08A2=%d 0954=%04X 0958=%04X 0852=%d", rd(0x08A2), rd(0x0954), rd(0x0958), rd(0x0852))
		if s ~= last then say(string.format("d%d f%04d %s", d, fr, s)) last = s end
	end
	if d ~= 0 and fr % 40 == 0 and fr < 1300 then
		client.screenshot(lib.OUT .. string.format("demos_%s_d%d_%04d.png", tag, d, fr))
	end
	lib.wait(1)
	fr, total = fr + 1, total + 1
end
say("end at " .. total)
f:close()
client.exit()
