-- fx67_option.lua: what the mode menu's OPTION entry actually opens.
--
-- The port's menu carries the entry and does nothing with it, and the
-- 80:81B6 dispatch only handles selections 0-2 (1P, VS, CHALLENGE) --
-- selection 3 falls through to loc_00828F, a bare JMP back to the title
-- loop. So either the option screen runs INSIDE sub_0FA56C before it
-- returns, or there is no screen at all. This walks the menu down to it
-- and selects it, shooting every step.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "option.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
say("mode menu up, items=" .. rd(0x0520))
client.screenshot(lib.OUT .. "opt_menu.png")

for i = 1, 3 do
	lib.press("Down", 4)
	lib.wait(20)
	client.screenshot(string.format("%sopt_down%d.png", lib.OUT, i))
	say(string.format("down %d: items=%d cursor-ish 0522=%04X",
	                  i, rd(0x0520), rd(0x0522)))
end

lib.press("Start", 4)
for i = 1, 20 do
	lib.wait(12)
	say(string.format("[%02d] 0520=%04X 0522=%04X 0A46=%04X 04DE=%04X",
	                  i, rd(0x0520), rd(0x0522), rd(0x0A46), rd(0x04DE)))
	client.screenshot(string.format("%sopt_%02d.png", lib.OUT, i))
end
f:close()
client.exit()
