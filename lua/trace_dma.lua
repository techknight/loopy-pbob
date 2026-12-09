-- trace_dma.lua: log every DMA kick from boot into 1P play, capturing the
-- channel parameters ($43x0-$43x6) at each $420B write. The A-bus source
-- addresses ARE the ROM offsets of every uploaded asset -- the definitive
-- map for the extractor.
--
-- Needs the BSNES core (System Bus domain + write hooks).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "dma_log.txt", "w"))
local n = 0

local function bus(addr)
	return memory.read_u8(addr, "System Bus")
end

local okscopes, scopes = pcall(event.availableScopes)
if okscopes then
	local i = 0
	while scopes[i] ~= nil do
		f:write("scope: " .. scopes[i] .. "\n")
		i = i + 1
	end
end

local ok, err = pcall(function()
	event.on_bus_write(function(addr, val, flags)
		n = n + 1
		local line = string.format("f=%d 420B=%02X:", emu.framecount(),
		                           val)
		for ch = 0, 7 do
			if val ~= 0 and (val & (1 << ch)) ~= 0 then
				local b = 0x4300 + ch * 0x10
				line = line .. string.format(
				    " [ch%d ctl=%02X dst=21%02X src=%02X%02X%02X len=%02X%02X]",
				    ch, bus(b), bus(b + 1), bus(b + 4),
				    bus(b + 3), bus(b + 2), bus(b + 6),
				    bus(b + 5))
			end
		end
		f:write(line .. "\n")
	end, 0x420B, "dma", "System Bus")
end)
f:write(ok and "hook installed\n" or ("HOOK FAILED: " .. tostring(err) .. "\n"))
f:flush()

-- Boot into play.
local function in_game() return memory.read_u8(0x920E, "WRAM") == 1 end
local function playing() return memory.read_u8(0x1FFB, "WRAM") == 1 end
local tries = 0
while not in_game() and tries < 40 do
	lib.press("Start", 4)
	lib.wait(120)
	tries = tries + 1
end
while not playing() do emu.frameadvance() end
lib.wait(60)

f:write(string.format("done; %d DMA kicks logged\n", n))
f:close()
client.exit()
