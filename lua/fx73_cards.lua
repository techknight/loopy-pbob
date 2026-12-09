-- fx73_cards.lua: the character cards between the Taito mark and the
-- title (the opening of sub_0F9EE3): a screenshot every eight frames
-- from f400 to f1400 with the module's counters $04D2..$04DC, $04F0 and
-- the brightness $0384 logged beside each, plus WRAM/VRAM dumps on
-- BUB's card and on BOB's for the extractor to be checked against.
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "cards.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

lib.wait(400)
local frame = 400
for i = 1, 125 do
	say(string.format("f%04d 04D2=%d 04D4=%d 04D6=%d 04D8=%d 04DA=%04X 04DC=%d 04F0=%04X 0384=%02X 0362=%04X",
	                  frame, rd(0x04D2), rd(0x04D4), rd(0x04D6), rd(0x04D8),
	                  rd(0x04DA), rd(0x04DC), rd(0x04F0),
	                  memory.read_u8(0x0384, "WRAM"), rd(0x0362)))
	client.screenshot(lib.OUT .. string.format("cards_%04d.png", frame))
	if frame == 480 then lib.dump_gfx_state("cards_bub") end
	if frame == 600 then lib.dump_gfx_state("cards_bob") end
	lib.wait(8)
	frame = frame + 8
end
say("done")
f:close()
client.exit()
