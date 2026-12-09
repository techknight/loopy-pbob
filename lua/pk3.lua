local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local GRID = 0x1D200
local A = tonumber(os.getenv("PB_CODE_A"))
local B = tonumber(os.getenv("PB_CODE_B"))
local TAG = os.getenv("PB_TAG") or "x"
savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
memory.write_u8(GRID + 2 * 0x20 + 1 * 2, A, "WRAM") -- (4,1)
memory.write_u8(GRID + 2 * 0x20 + 3 * 2, B, "WRAM") -- (4,3)
memory.write_u8(0x08D2, 1, "WRAM")
lib.wait(40, { Right = true }) -- aim far right, away from the pokes
lib.press("B", 4)
lib.wait(400)
client.screenshot(lib.OUT .. "pk_" .. TAG .. ".png")
local g = assert(io.open(lib.OUT .. "pk_" .. TAG .. "_grid.bin", "wb"))
g:write(memory.read_bytes_as_binary_string(0x1D1C0, 0x180, "WRAM"))
g:close()
client.exit()
