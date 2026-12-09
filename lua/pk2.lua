local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local GRID = 0x1D200
savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
-- poke specials into row 4, anchored under row 3
local pokes = { { 4, 1, 9 }, { 4, 3, 10 }, { 4, 5, 11 }, { 4, 7, 12 } }
for _, p in ipairs(pokes) do
	memory.write_u8(GRID + (p[1] // 2) * 0x20 + (p[1] % 2) * 0x10 + p[2] * 2,
	                p[3], "WRAM")
end
client.screenshot(lib.OUT .. "pk_before.png")
lib.press("Start", 4)   -- pause
lib.wait(60)
client.screenshot(lib.OUT .. "pk_paused.png")
lib.press("Start", 4)   -- unpause
lib.wait(60)
client.screenshot(lib.OUT .. "pk_after.png")
local g = assert(io.open(lib.OUT .. "pk_grid.bin", "wb"))
g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
g:close()
client.exit()
