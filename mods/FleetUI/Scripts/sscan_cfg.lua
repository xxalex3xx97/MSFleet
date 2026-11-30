-- Manual sector scan command/state files for the Fleet window (Attackers Sectors list Scan button).
-- Plain module (no UE calls) so tests/test_fleet_sscan.py can run it under lua.exe.
-- SectorScanReq.txt (Lua-written): seq|sectorId. SectorScan.txt (engine): state|sector|seq|msg, state = idle/scanning/done/fail.
local M = {}
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
M.DATA = SRC and (SRC .. "../../MSFleet/dlls/") or "ue4ss/Mods/MSFleet/dlls/"   -- same derivation as danger_cfg.lua
M.REQ_FILE = M.DATA .. "SectorScanReq.txt"
M.STATE_FILE = M.DATA .. "SectorScan.txt"

local STATES = { idle = true, scanning = true, done = true, fail = true }

function M.req_text(seq, id) return seq .. "|" .. id .. "\n" end

-- text -> { state, sector, seq, msg }. nil/empty/bad state -> idle. msg may contain '|'.
function M.parse_state(text)
  local idle = { state = "idle", sector = "", seq = 0, msg = "" }
  if type(text) ~= "string" then return idle end
  local line = text:match("[^\r\n]+")
  if not line then return idle end
  local st, sec, seq, msg = line:match("^([^|]*)|([^|]*)|([^|]*)|?(.*)$")
  if not st or not STATES[st] then return idle end
  return { state = st, sector = sec, seq = tonumber(seq) or 0, msg = msg or "" }
end

function M.busy(st) return st.state == "scanning" end

function M.row_text(st, rowId)
  if M.busy(st) and tostring(st.sector) == tostring(rowId) then return "scanning..." end
  return nil
end

-- returns newseq, ok (ok=false on open failure)
function M.write_req(id, seqprev)
  local seq = math.max(os.time() * 1000, (seqprev or 0) + 1)
  local fh = io.open(M.REQ_FILE, "wb")
  if not fh then return seq, false end
  local ok = fh:write(M.req_text(seq, id))
  fh:close()
  return seq, ok ~= nil
end

-- repaint signature: scan state+seq and the danger rows (count/level) so the Sectors list repaints when either file changes
function M.sig(st, rows)
  local p = { tostring(st.state), tostring(st.seq), tostring(st.sector) }
  for _, r in ipairs(rows or {}) do p[#p + 1] = tostring(r.id) .. "=" .. tostring(r.count) .. "/" .. tostring(r.level) end
  return table.concat(p, ",")
end

return M
