-- fx90_vsdeal.lua: verifies 80:9E28..9E31 on the original. Every played
-- versus round P2 must start on the slot and on-deck balls P1 was dealt, with
-- $0824 = 2 and $0A6E = 0. Logs every change of the four ball variables
-- $0862/$086E (P1) and $0864/$0870 (P2), every change of the round number,
-- and each time the field goes to the starting shape (rows 0-4 of both fields
-- full, row 5 empty). P1 holds fire for 900 frames from the start of each
-- field, so the deal is seen before any shot; the computer may fire, which
-- changes only its own two variables. Then B pulses play the round out.
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vsdeal.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local ROWS = { 8, 7, 8, 7, 8 }
local function fresh(base)
	for r = 1, 5 do
		for c = 0, 7 do
			local v = rd(base + (r - 1) * 0x10 + c * 2)
			if (c < ROWS[r]) ~= (v ~= 0) then return false end
		end
	end
	for c = 0, 7 do
		if rd(base + 5 * 0x10 + c * 2) ~= 0 then return false end
	end
	return true
end

client.speedmode(800)
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
say(string.format("menu up after %d Starts", guard))
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(90)

local frames, was, last, lastround, hold, fields = 0, false, "", -1, 0, 0
while fields < 8 and frames < 120000 do
	local now = rd(0x0824) == 2 and fresh(0x1D200) and fresh(0x1D300)
	if now and not was then
		fields = fields + 1
		hold = 900
		say(string.format("f=%d START-SHAPE field #%d 0824=%d 0A6E=%d cpu=%04X/%04X",
		    frames, fields, rd(0x0824), rd(0x0A6E), rd(0x0ABC), rd(0x0ABE)))
		client.screenshot(string.format("%svsdeal_%02d.png", lib.OUT, fields))
	end
	was = now
	local r = rd(0x0992)
	if r ~= lastround then
		say(string.format("f=%d round number %d", frames, r))
		lastround = r
	end
	local a, b, c, d = rd(0x0862), rd(0x0864), rd(0x086E), rd(0x0870)
	local t = string.format("P1 slot=%X next=%X  P2 slot=%X next=%X", a, c, b, d)
	if t ~= last then
		say(string.format("f=%d %s %s", frames, t, (a == b and c == d) and "SAME" or ""))
		last = t
	end
	if hold > 0 then
		hold = hold - 1
	else
		local n = frames % 24
		if n < 2 then joypad.set({ B = true }, 1)
		elseif rd(0x0824) ~= 2 and n >= 12 and n < 14 then joypad.set({ Start = true }, 1) end
	end
	emu.frameadvance()
	frames = frames + 1
end
say(string.format("end: fields %d frames %d", fields, frames))
f:close()
client.exit()
