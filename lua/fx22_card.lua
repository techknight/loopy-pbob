-- fx22_card.lua: capture the 1P round-start card (ROUND X / READY?)
-- from the saved MODES-menu state.
local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

savestate.load(lib.OUT .. "menu_us_p0.State")
lib.wait(10)
lib.press("A", 2)      -- 1P PLAY
lib.wait(40)
lib.press("A", 2)      -- FROM THE BEGINNING
lib.wait(60)
for i = 1, 24 do
	lib.wait(15)
	client.screenshot(string.format("%scard_%02d.png", lib.OUT, i))
	if i == 5 then
		lib.dump_gfx_state("card_state")
	end
end
console.log("fx22 done")
client.exit()
