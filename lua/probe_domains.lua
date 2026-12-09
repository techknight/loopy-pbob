-- probe_domains.lua: log every memory domain and its true size. BizHawk
-- returns 0-indexed arrays, so walk indices explicitly -- ipairs starts at
-- 1 and silently drops the first entry (and stopped early on the last try).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local list = memory.getmemorydomainlist()
local f = assert(io.open(lib.OUT .. "domains.txt", "w"))
local i = 0
while true do
	local name = list[i]
	if name == nil then break end
	f:write(string.format("[%d] %-20s %d\n", i, name,
	                      memory.getmemorydomainsize(name)))
	i = i + 1
end
f:write(string.format("total %d domains\n", i))
f:close()
client.exit()
