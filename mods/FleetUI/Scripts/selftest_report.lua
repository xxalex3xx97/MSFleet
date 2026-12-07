-- Self-test report text: pure. R.lines(data) -> list of lines; R.write(writer, data) calls writer(line) for each.
-- Unit-tested with lua.exe (tests/test_fleet_selftest_engine.py). Engine data: see selftest_engine.lua Engine:data.
local R = {}

function R.lines(d)
  local L = {}
  local function add(s) L[#L + 1] = s end
  if not d.finished then add("INCOMPLETE: self-test not finished") end
  add("MSFleet self-test report")
  for _, kv in ipairs(d.header or {}) do add(type(kv) == "string" and kv or (tostring(kv[1]) .. ": " .. tostring(kv[2]))) end
  if d.abort then add("Aborted: " .. d.abort) end

  add("")
  add("Steps:")
  local cnt = { PASS = 0, FAIL = 0, SKIP = 0, ABORT = 0 }
  for _, r in ipairs(d.results or {}) do
    cnt[r.result] = (cnt[r.result] or 0) + 1
    local det = (r.detail and r.detail ~= "") and (" " .. r.detail) or ""
    add(string.format("[%s] %s %s (%s, %.1f s)%s", r.result, tostring(r.id), tostring(r.name), tostring(r.risk), r.secs or 0, det))
  end
  add(string.format("PASS %d FAIL %d SKIP %d ABORT %d", cnt.PASS, cnt.FAIL, cnt.SKIP, cnt.ABORT))
  add("Restore: " .. (d.restore_ok and "OK" or "FAILED"))
  for _, n in ipairs(d.restore_notes or {}) do add("  - " .. n) end
  local mm = d.mismatch or {}
  add("Restore verdict: " .. (d.ship_lost and "SHIP DESTROYED (not restored)" or not d.restore_ok and "restore failed"
    or (#mm > 0 and "restore incomplete" or "clean restore")))
  add("Restore mismatches:")
  if #mm == 0 then add("  none") end
  for _, x in ipairs(mm) do
    add(string.format("  RESTORE MISMATCH %s x%s left in %s%s", tostring(x.item), tostring(x.qty), tostring(x.where),
      (x.note and x.note ~= "") and (" (" .. x.note .. ")") or ""))
  end

  add("")
  add("Items moved:")
  if not d.moved or #d.moved == 0 then add("  none") end
  for _, m in ipairs(d.moved or {}) do
    local ret = m.returned_ok and "returned ok"
      or ("left " .. tostring(m.left or m.qty) .. " not returned" .. (m.note and (" (" .. m.note .. ")") or ""))
    add(string.format("  %s x%s  %s -> %s  %s", tostring(m.item), tostring(m.qty), tostring(m.from), tostring(m.to), ret))
  end

  add("")
  add("Files touched:")
  if not d.files or #d.files == 0 then add("  none") end
  for _, p in ipairs(d.files or {}) do add("  " .. tostring(p)) end

  add("")
  add("Snapshot vs final:")
  if not d.diff or #d.diff == 0 then add("  no differences") end
  for _, l in ipairs(d.diff or {}) do add("  " .. tostring(l)) end
  return L
end

function R.write(writer, d)
  local L = R.lines(d)
  for _, l in ipairs(L) do writer(l) end
  return #L
end

return R
