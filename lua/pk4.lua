local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")
local GRID = 0x1D200
local A = tonumber(os.getenv("PB_CODE_A"))
local B = tonumber(os.getenv("PB_CODE_B"))
local TAG = os.getenv("PB_TAG") or "x"
local DIR = os.getenv("PB_DIR") or "Right"
savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
memory.write_u8(GRID + 2 * 0x20 + 1 * 2, A, "WRAM")
memory.write_u8(GRID + 2 * 0x20 + 3 * 2, B, "WRAM")
memory.write_u8(0x08D2, 1, "WRAM")
lib.wait(40, { [DIR] = true })
lib.press("B", 4)
lib.wait(400)
client.screenshot(lib.OUT .. "pk4_" .. TAG .. ".png")
lib.dump("WRAM", lib.OUT .. "pk4_" .. TAG .. "_wram.bin")
lib.dump("VRAM", lib.OUT .. "pk4_" .. TAG .. "_vram.bin")
client.exit()
