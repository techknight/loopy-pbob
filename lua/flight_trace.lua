-- flight_trace.lua: per-frame trace of the projectile state region while a
-- shot is in flight, to locate the position/velocity variables.
--
-- Loads the in-play savestate, aims (optional PB_AIM = signed count of L/R
-- steps), fires, and logs WRAM $7E0840..$7E08C0 every frame for 150 frames
-- as CSV (frame, then byte columns). Monotonic ramps in the CSV are the
-- position fixed-points; constant nonzero columns are the velocity.
--
-- Run: scripts/run-bizhawk.ps1 -Lua lua\flight_trace.lua

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local AIM = tonumber(os.getenv("PB_AIM") or "0")
-- Window is configurable: the projectile position did NOT turn out to live
-- in 0x840..0x8C0 (those are launcher/feed animations); sweep wider.
local BASE = tonumber(os.getenv("PB_BASE") or "0x0840")
local LEN = tonumber(os.getenv("PB_LEN") or "0x80")

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)

if AIM > 0 then
	lib.wait(AIM, { R = true })
elseif AIM < 0 then
	lib.wait(-AIM, { L = true })
end
lib.wait(10)

local f = assert(io.open(lib.OUT .. string.format("flight_aim%+d.csv", AIM),
                         "w"))
local header = { "frame" }
for i = 0, LEN - 1 do header[#header + 1] = string.format("%04x", BASE + i) end
f:write(table.concat(header, ",") .. "\n")

local function snap(frame)
	local row = { tostring(frame) }
	for i = 0, LEN - 1 do
		row[#row + 1] = tostring(memory.read_u8(BASE + i, "WRAM"))
	end
	f:write(table.concat(row, ",") .. "\n")
end

snap(0)
lib.press("B", 4)
for n = 1, 150 do
	emu.frameadvance()
	snap(n)
end
f:close()
client.screenshot(lib.OUT .. string.format("flight_aim%+d.png", AIM))
console.log("flight_trace: done")
client.exit()
