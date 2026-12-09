local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local f = assert(io.open(lib.OUT .. "hooktest.txt", "w"))
local counts = {}
local function hook(addr, label)
	local ok, err = pcall(function()
		event.on_bus_write(function(a, v, fl)
			counts[label] = (counts[label] or 0) + 1
		end, addr, label, "System Bus")
	end)
	f:write(string.format("%s @%06X: %s\n", label, addr,
	        ok and "ok" or tostring(err)))
end
hook(0x7E1FFB, "wram-flag")
hook(0x00420B, "dma-b00")
hook(0x420B, "dma-raw")
hook(0x7E0000, "wram0")
lib.wait(600, { Start = true })
for k, v in pairs(counts) do f:write(k .. " fired " .. v .. "\n") end
f:write("end\n")
f:close()
client.exit()
