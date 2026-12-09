-- fx93_vs_sounds.lua: three readings on the original.
-- (1) The title lockout: $0B60, $04E0, $04DE from power-on through the first
--     title, and whether Start is honoured during the hold.
-- (2) Versus against the computer with P1 never firing by hand: every sound
--     with both players' states, so any $03 not preceded by P1's own hurry is
--     the computer's, and what a decided round sends.
-- (3) The record words $0B4C/$0B4E/$0B50 and $0B5E around the continue screen,
--     answering YES then NO, beside the session totals $0960/$0962/$096C.
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local function rd8(a) return memory.read_u8(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vs_sounds.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local frame, last_w = 0, rd8(0x04F6)
local counts = {}
local function poll()
	local w = rd8(0x04F6)
	while last_w ~= w do
		local slot, id = rd8(0x050A + last_w), rd8(0x0512 + last_w)
		if slot == 9 then
			counts[id] = (counts[id] or 0) + 1
			say(string.format("f%06d SFX %02X st1=%d st2=%d loser=%d",
			    frame, id, rd(0x0852), rd(0x0854), rd(0x0994)))
		end
		last_w = (last_w + 1) % 8
	end
end

local rec = ""
local function poll_rec()
	local s = string.format("cpu=%X/%X/%X new=%X session=%X/%X/%X",
	    rd(0x0B4C), rd(0x0B4E), rd(0x0B50), rd(0x0B5E),
	    rd(0x0960), rd(0x0962), rd(0x096C))
	if s ~= rec then
		say(string.format("f%06d record %s", frame, s))
		rec = s
	end
end

local function step(buttons)
	if buttons then joypad.set(buttons, 1) end
	emu.frameadvance()
	frame = frame + 1
	poll()
	poll_rec()
end

client.speedmode(800)

-- (1) Up to the first title, logging the three words as they change, and
-- pressing Start on every other frame of the hold to see what it does. The
-- reset has to have run before $0520 means anything, and frame 0's RAM is
-- whatever the core powers on with. $0B60 itself says the title is coming:
-- the intro and the cards do not clear it, only the title's own 8F:A381.
idle = nil
for _ = 1, 60 do step() end
local last, was_set, set_at, entered, left_at = "", false, nil, nil, nil
for _ = 1, 3000 do
	local h, c, t = rd(0x0B60), rd(0x04E0), rd(0x04DE)
	local s = string.format("0B60=%04X 04E0=%04X 04DE=%04X 0520=%d", h, c, t, rd(0x0520))
	if s ~= last and (entered or h ~= 0) and not left_at then
		say(string.format("f%06d %s", frame, s))
	end
	if h ~= 0 and not was_set then
		was_set, set_at = true, frame
	end
	-- The hold counts $04E0 down from $5A with $04DE standing at $258.
	if h ~= 0 and t == 0x258 and c == 0x5A and not entered then
		entered = frame
		say(string.format("f%06d title entered", frame))
		client.screenshot(lib.OUT .. "vs_sounds_hold0.png")
	end
	if entered and not left_at and h == 0 then
		left_at = frame
		say(string.format("f%06d hold over, %d frames after the title began", frame, frame - entered))
	end
	if left_at and rd(0x0520) ~= 0 then
		say(string.format("f%06d the menu is up, %d frames after the title began", frame, frame - entered))
		break
	end
	-- Before the title, push the intro along; in the hold keep pressing.
	if frame % 2 == 0 then
		if entered then step({ Start = true })
		elseif was_set and frame % 240 == 0 then step({ Start = true })
		else step() end
	else
		step()
	end
	last = s
end
if not entered then say("no hold seen: " .. last) end

-- (2) VS PLAY, against the computer, and hands off.
for _ = 1, 30 do step() end
for _ = 1, 4 do step({ Down = true }) end
for _ = 1, 30 do step() end
for _ = 1, 4 do step({ Start = true }) end
for _ = 1, 90 do step() end
for _ = 1, 4 do step({ Start = true }) end
say("--- versus ---")

-- Hands off until the computer has won the match, which is $0962 reaching 2
-- with P1 never scoring. Then its closing card and the continue screen.
for _ = 1, 40000 do
	step()
	if rd(0x0962) >= 2 then break end
end
for _ = 1, 700 do step() end
client.screenshot(lib.OUT .. "vs_sounds_q.png")
-- A session that beats the empty record: P1 is credited a round by hand,
-- since sitting still never wins one, and the answer is NO. 8F:B245 should
-- judge it and set bit 1 of $0B5E as the screen goes.
memory.write_u16_le(0x0960, 1, "WRAM")
say(string.format("f%06d credited P1 a round by poke, answering NO, cursor 04DA=%d", frame, rd(0x04DA)))
for _ = 1, 4 do step({ Down = true }) end
for _ = 1, 20 do step() end
say(string.format("f%06d cursor 04DA=%d", frame, rd(0x04DA)))
client.screenshot(lib.OUT .. "vs_sounds_no.png")
for _ = 1, 4 do step({ Start = true }) end
-- NO is the GAME OVER form first, up to 600 frames ($04F0, 8F:B444..B457).
-- 8F:B245 runs as that goes, and RESULTS follows.
for _ = 1, 1000 do step() end
say(string.format("f%06d past GAME OVER", frame))
client.screenshot(lib.OUT .. "vs_sounds_end.png")
local t = {}
for id, n in pairs(counts) do t[#t + 1] = string.format("%02X:%d", id, n) end
table.sort(t)
say("totals " .. table.concat(t, " "))
f:close()
client.exit()
