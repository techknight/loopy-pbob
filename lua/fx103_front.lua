-- fx103_front.lua: one front-end screen of the original, named by PB_PATH, for a
-- frame comparison with the port: menu, where, opponent, option, control, password.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local function rd(a) return memory.read_u16_le(a, "WRAM") end
local path = os.getenv("PB_PATH") or "menu"
local tag = os.getenv("PB_TAG") or "us"

local function down(n)
	for _ = 1, n do lib.press("Down", 4) lib.wait(16) end
end
local function ok()
	lib.press("Start", 4)
	lib.wait(70)
end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
lib.wait(40)
if path == "where" then
	ok()
elseif path == "opponent" then
	down(1)
	ok()
elseif path == "option" then
	down(3)
	ok()
elseif path == "control" then
	down(3)
	ok()
	down(3)
	ok()
elseif path == "password" then
	ok()
	down(1)
	ok()
end
lib.wait(30)
client.screenshot(lib.OUT .. string.format("front_%s_%s.png", tag, path))
client.exit()
