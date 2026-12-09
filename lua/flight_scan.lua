-- flight_scan.lua: locate the projectile position variables by brute force.
-- Fire from the in-play savestate, then dump ALL of WRAM on four
-- consecutive mid-flight frames; constant nonzero deltas across the dumps
-- are the position fixed-points (tools side does the diffing).
--
-- PB_AIM: signed L/R steps before firing (default +10 so both axes move).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local AIM = tonumber(os.getenv("PB_AIM") or "10")

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
if AIM > 0 then
	lib.wait(AIM, { Right = true }) -- d-pad: the fast aim control
elseif AIM < 0 then
	lib.wait(-AIM, { Left = true })
end
lib.wait(10)
lib.press("B", 4)
lib.wait(12) -- well into flight, before any wall contact
for f = 0, 3 do
	lib.dump("WRAM", string.format("%sfscan_%d.bin", lib.OUT, f))
	client.screenshot(string.format("%sfscan_%d.png", lib.OUT, f))
	emu.frameadvance()
end
console.log("flight_scan: done")
client.exit()
