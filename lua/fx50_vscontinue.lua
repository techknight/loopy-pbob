-- fx50_vscontinue.lua: reach the versus CONTINUE? screen (sub_0FB26C) and
-- record it -- screenshots plus VRAM and the map shadows, so its big
-- lettering, its YES/NO lines and the credit line can be traced to the
-- streams sub_0FB26C uploads.
--
-- Same idea as fx49: never fire, lose both rounds to the computer, and
-- wait. sub_0FB26C is recognisable by the pair it sets on entry --
-- $04DC = 1 (its B0) and $04DE = 0x78, the countdown it starts on.
--
-- Snes9x core (WRAM only). Output to lua/out/vsq_*.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local W = {
	d2 = 0x04D2, d4 = 0x04D4, d6 = 0x04D6, d8 = 0x04D8,
	da = 0x04DA, dc = 0x04DC, de = 0x04DE, e0 = 0x04E0,
	e8 = 0x04E8, f0 = 0x04F0, s51a = 0x051A,
	credits = 0x0B04, abc = 0x0ABC, abe = 0x0ABE,
	win1 = 0x095C, win2 = 0x095E, exit = 0x0838, versus = 0x0824,
	bg1 = 0x0362, bg2 = 0x0364, bg3 = 0x0366,
}

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "vscontinue.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local names = {}
for k in pairs(W) do names[#names + 1] = k end
table.sort(names)

local function snapshot(tag)
	local parts = {}
	for _, k in ipairs(names) do
		parts[#parts + 1] = string.format("%s=%04X", k, rd(W[k]))
	end
	say(string.format("[%s] f=%d %s", tag, emu.framecount(),
	                  table.concat(parts, " ")))
end

lib.wait(400)
local guard = 0
while rd(0x0520) == 0 and guard < 40 do
	lib.press("Start", 4)
	lib.wait(56)
	guard = guard + 1
end
assert(rd(0x0520) ~= 0, "never reached the mode menu")
lib.wait(30)
lib.press("Down", 4)
lib.wait(30)
lib.press("Start", 4)
lib.wait(150)
lib.press("Start", 4)
lib.wait(240)
snapshot("card")

local up, shots = 0, 0
for i = 1, 40000 do
	emu.frameadvance()
	if i % 60 == 0 then
		snapshot("t" .. i)
	end
	if up == 0 and rd(W.dc) == 1 and rd(W.de) == 0x78 then
		up = i
		say("continue screen up at frame " .. emu.framecount())
	end
	if up ~= 0 and (i - up) % 30 == 0 and shots < 20 then
		shots = shots + 1
		client.screenshot(string.format("%svsq_%02d.png", lib.OUT, shots))
		if shots == 3 then
			lib.dump_gfx_state("vsq_st")
		end
	end
	if up ~= 0 and shots >= 20 then
		break
	end
end
snapshot("end")
say("done")
f:close()
client.exit()
