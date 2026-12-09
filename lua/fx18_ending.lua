-- fx18_ending.lua: defeat the boss and capture what follows.
--
-- Boss HP lives at $7E0AAC (starts 12, one per centre hit, restored on
-- a fight reset -- fx17). Poke it to 1, land one straight hit, then
-- observe the victory/ending hands-off with a long screenshot + VRAM
-- capture run.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local HP = 0x0AAC

local log = assert(io.open(lib.OUT .. "fx18.log", "w"))
local function say(s)
	log:write(s .. "\n")
	log:flush()
	console.log(s)
end

savestate.load(lib.OUT .. "post99.State")
lib.wait(150)
memory.write_u8(HP, 1, "WRAM")
say("hp poked to 1")

local won = false
for shot = 1, 12 do
	lib.press("B", 4)
	for _ = 1, 200 do
		emu.frameadvance()
		if memory.read_u8(HP, "WRAM") == 0 then
			won = true
			break
		end
	end
	say(string.format("shot %d: hp=%d", shot,
	                  memory.read_u8(HP, "WRAM")))
	if won then break end
	-- keep HP pinned in case a reset restored it
	memory.write_u8(HP, 1, "WRAM")
end
say(won and "boss down!" or "no kill in 12 shots")
savestate.save(lib.OUT .. "boss_down.State")

for i = 1, 90 do
	lib.wait(60)
	client.screenshot(string.format("%sending_%02d.png", lib.OUT, i))
	if i % 10 == 0 then
		lib.dump("VRAM", string.format("%sending_vram%02d.bin",
		                               lib.OUT, i))
	end
	-- After a minute, start tapping Start in case the ending waits.
	if i > 60 and i % 5 == 0 then lib.press("Start", 4) end
end
savestate.save(lib.OUT .. "ending_end.State")
client.screenshot(lib.OUT .. "ending_final.png")
say("fx18 done")
log:close()
client.exit()
