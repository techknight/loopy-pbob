-- fx70_vscompress.lua: a versus compress in the original, frame by frame.
--
-- State 7 (sub_00A426) shifts the grid down a row, and in versus state 8
-- (sub_00A497) then deals the vacated top row a cell a frame, where 1P
-- goes straight to state 9 and its top row stays $FF. What this records
-- is WHERE that row is drawn: the OPT scroll (sub_00829A / $08CA) runs
-- for every mode, so either the versus ceiling descends with the field
-- or the new row appears at the top. Screenshots + the BG1/BG2 map
-- shadows + the grid around the first P1 compress of a computer match.
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vscmp.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function grid(tag, base)
	say(tag)
	for r = -1, 12 do
		local s = ""
		for c = 0, 7 do
			s = s .. string.format("%02X ", rd(base + r * 0x10 + c * 2))
		end
		say(string.format("  row %2d: %s", r, s))
	end
end

local function vars(tag)
	say(string.format("%s: st1=%X st2=%X cnt1=%d cnt2=%d 0994=%04X 0892=%04X "
	                  .. "08D2=%d 08E2=%d 0856=%d 08CA=%04X 08A6=%04X 0838=%04X",
	                  tag, rd(0x0852), rd(0x0854), rd(0x08A2), rd(0x08A4),
	                  rd(0x0994), rd(0x0892), rd(0x08D2), rd(0x08E2),
	                  rd(0x0856), rd(0x08CA), rd(0x08A6), rd(0x0838)))
	local s = ""
	for i = 0, 11 do
		s = s .. string.format("%04X ", rd(0x1D0C0 + i * 2))
	end
	say("  OPT $7FD0C0: " .. s)
end

local function shot(tag)
	client.screenshot(lib.OUT .. "vscmp_" .. tag .. ".png")
	lib.dump("WRAM", lib.OUT .. "vscmp_" .. tag .. "_bg.bin", 0x1B000,
	         0x1000)
	lib.dump("WRAM", lib.OUT .. "vscmp_" .. tag .. "_bg8.bin", 0x1B800,
	         0x800)
	vars(tag)
	grid("  grid P1 $7FD200", 0x1D200)
end

-- Menu -> VS PLAY -> COMPUTER -> round (as fx45_vsatk.lua).
lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(90)
lib.press("Start", 4)   -- OPPONENT? COMPUTER
lib.wait(120)
lib.press("Start", 4)   -- through the character card
lib.wait(240)
shot("start")

-- Fire straight up until P1's countdown is about to compress, then
-- watch every frame of the shot that does it.
local fired, n = 0, 0
while n < 6000 do
	local st, left = rd(0x0852), rd(0x08D2)
	if st == 0 and rd(0x098C) == 0 then
		if left == 1 then
			shot("pre")
			lib.press("B", 4)
			fired = fired + 1
			-- Now frame by frame through the landing and state 8.
			local k, seen8 = 0, 0
			while k < 400 do
				lib.wait(1)
				k = k + 1
				local s = rd(0x0852)
				if s >= 7 or seen8 > 0 then
					local r0 = ""
					for c = 0, 7 do
						r0 = r0 .. string.format("%02X ", rd(0x1D200 + c * 2))
					end
					vars(string.format("f%03d row0=%s", k, r0))
				end
				if s == 8 then
					seen8 = seen8 + 1
					if seen8 == 1 or seen8 == 4 or seen8 == 8 then
						shot(string.format("s8_%02d", seen8))
					end
				elseif seen8 > 0 and s ~= 8 then
					shot("after")
					lib.wait(30)
					shot("after30")
					break
				elseif s == 7 then
					shot("s7")
				end
			end
			break
		end
		-- Spread the shots over the columns so the stack does not
		-- reach the deadline before the compress: swing the aim a
		-- little further left or right each time.
		local swing = fired % 4
		if swing == 1 then lib.wait(24, { Left = true })
		elseif swing == 2 then lib.wait(48, { Right = true })
		elseif swing == 3 then lib.wait(24, { Left = true }) end
		lib.press("B", 4)
		fired = fired + 1
	end
	lib.wait(1)
	n = n + 1
end
say(string.format("fired %d, frames %d", fired, n))
f:close()
client.exit()
