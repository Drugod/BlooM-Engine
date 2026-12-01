# SPDX-License-Identifier: GPL-3.0-or-later
# Test-only extractor. Runs the official Obsidian v20 portable with an injected
# probe and dumps every reachable data table as JSON lines, keeping the exact
# pairs() order of each table, shared table identity and the source location of
# every function. The engine never runs Lua: the dump is converted into C++ data
# by the -IncludeOutput option.
#  -Stage setup : end of ob_build_setup (GAME, PARAM, PREFABS, OB_CONFIG, ...).
#  -Stage build : entry of Level_build_it for the first level (LEVEL, SEEDS and
#                 every upper-case global table), plus three RNG samples that
#                 locate the xoshiro position.
#  -StopAfter   : with -Stage build, a statement of Level_build_it (for example
#                 'Level_init(LEVEL)'). The probe then also records the order of
#                 every pairs() call from the entry onwards (v20-pairs.log) and
#                 dumps the state after that statement (v20-exit.jsonl) with
#                 three more RNG samples, all in the same run.
param(
    [string]$Reference = 'build-phase127-reference/portable',
    [string]$Configuration = 'build-phase128-reference/12345/settings.cfg',
    [string]$OutputDirectory = 'build-phase129-reference/data-export',
    [string]$IncludeOutput,
    [ValidateSet('setup','build')][string]$Stage = 'setup',
    [string]$StopAfter,
    [string]$StopFile = 'level.lua',
    [switch]$TraceGrower,
    [switch]$TraceRandom,
    # Write the exit dump at -StopAfter but let Obsidian finish the WAD.
    [switch]$ContinueAfterStop,
    # Cut at the N-th execution of -StopAfter (for example the second level).
    [int]$StopAfterCount = 1,
    # Where the build-stage entry dump is taken: at Level_build_it (default)
    # or before Level_make_all in ob_build_cool_shit (episode and level
    # preparation; cut with -StopAfter 'function Level_build_it(LEVEL, SEEDS)').
    [ValidateSet('build_it','make_all','setup')][string]$EntryAt = 'build_it'
)
$ErrorActionPreference = 'Stop'
if ($StopAfter -and $Stage -ne 'build') { throw '-StopAfter requires -Stage build.' }
$referencePath = (Resolve-Path -LiteralPath $Reference).Path
$configPath = (Resolve-Path -LiteralPath $Configuration).Path
$output = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$install = Join-Path $output 'portable'
if (Test-Path -LiteralPath $install) { Remove-Item -LiteralPath $install -Recurse -Force }
Copy-Item -LiteralPath $referencePath -Destination $install -Recurse
$pin = '1465F924585190DA4CCD5845E89B50AE6355B15C558594E3811392C623FC7BB1'
if ((Get-FileHash -LiteralPath "$install/obsidian.exe").Hash -ne $pin) { throw 'Unexpected Obsidian binary.' }

$dump = (Join-Path $output "v20-$Stage.jsonl").Replace('\', '/')
$exitDump = (Join-Path $output 'v20-exit.jsonl').Replace('\', '/')
$pairsLog = (Join-Path $output 'v20-pairs.log').Replace('\', '/')
$randomLog = (Join-Path $output 'v20-random.log').Replace('\', '/')
$backendLog = (Join-Path $output 'v20-backend.log').Replace('\', '/')

# BLOOM_DUMP(path, names, locals, with_rng) writes one dump. It keeps raw pairs
# so that the pairs() recorder does not see the probe's own traversals.
$library = @'
  local raw_pairs, raw_ipairs = pairs, ipairs
  local function quote(s)
    return '"' .. s:gsub('[%z\1-\31\\"\127-\255]', function(ch)
      if ch == '"' or ch == '\\' then return '\\' .. ch end
      return string.format('\\u%04x', ch:byte())
    end) .. '"'
  end
  local function number(n)
    if n ~= n then return '{"$n":"nan"}' end
    if n == math.huge then return '{"$n":"inf"}' end
    if n == -math.huge then return '{"$n":"-inf"}' end
    if n == math.floor(n) and math.abs(n) < 2^53 then return string.format('%d', n) end
    return string.format('%.17g', n)
  end
  BLOOM_TABLE_IDS = {}
  function BLOOM_DUMP(path, names, locals, with_rng, with_modules)
    local out = assert(io.open(path, "wb"))
    local ids, queue, head, next_id = {}, {}, 1, 0
    local function encode(v)
      local t = type(v)
      if t == 'string' then return quote(v) end
      if t == 'number' then return number(v) end
      if t == 'boolean' then return tostring(v) end
      if t == 'table' then
        local id = ids[v]
        if not id then
          next_id = next_id + 1
          id = next_id
          ids[v] = id
          queue[#queue + 1] = v
        end
        return '{"$t":' .. id .. '}'
      end
      if t == 'function' then
        local info = debug.getinfo(v, 'S')
        return '{"$f":' .. quote(info.short_src .. ':' .. tostring(info.linedefined)) .. '}'
      end
      return '{"$u":' .. quote(t) .. '}'
    end
    local root_line = {}
    for _, name in raw_ipairs(names) do
      local value = locals[name]
      if value == nil then value = rawget(_G, name) end
      root_line[#root_line + 1] = quote(name) .. ':' .. encode(value)
    end
    out:write('{"roots":{' .. table.concat(root_line, ',') .. '}}\n')
    while head <= #queue do
      local tab = queue[head]
      head = head + 1
      local parts = {}
      for k, v in raw_pairs(tab) do
        parts[#parts + 1] = encode(k)
        parts[#parts + 1] = encode(v)
      end
      local mt = getmetatable(tab)
      local line = '{"id":' .. ids[tab] .. ',"kv":[' .. table.concat(parts, ',') .. ']'
      if mt then line = line .. ',"mt":' .. encode(mt) end
      out:write(line .. '}\n')
    end
    local modules = {}
    if with_modules then
      for index, mod in raw_ipairs((GAME and GAME.modules) or {}) do
        local hooks = {}
        for name, func in raw_pairs(mod.hooks or {}) do hooks[#hooks + 1] = quote(name) .. ':' .. encode(func) end
        modules[#modules + 1] = '{"index":' .. index .. ',"name":' .. quote(tostring(mod.name)) ..
          ',"priority":' .. encode(mod.priority or 50) .. ',"hooks":{' .. table.concat(hooks, ',') .. '}}'
      end
    end
    out:write('{"modules":[' .. table.concat(modules, ',') .. ']}\n')
    if with_rng then
      local scalars, sorted = {}, {}
      for name, value in raw_pairs(_G) do
        local t = type(value)
        if type(name) == 'string' and name:match('^[A-Z][A-Z0-9_]*$') and (t == 'number' or t == 'string' or t == 'boolean') then
          sorted[#sorted + 1] = name
        end
      end
      table.sort(sorted)
      for _, name in raw_ipairs(sorted) do scalars[#scalars + 1] = quote(name) .. ':' .. encode(rawget(_G, name)) end
      out:write('{"scalars":{' .. table.concat(scalars, ',') .. '}}\n')
      local samples = {}
      for i = 1, 3 do samples[i] = string.format('%.17g', gui.random_int()) end
      out:write('{"rng":{"seed":' .. quote(tostring(OB_CONFIG.seed)) .. ',"samples":[' .. table.concat(samples, ',') .. ']}}\n')
    end
    out:write('{"end":' .. next_id .. '}\n')
    out:close()
    BLOOM_TABLE_IDS = ids
    gui.printf("\nBLOOM_DATA_EXPORT %s %d tables\n", path, next_id)
  end
  function BLOOM_BUILD_NAMES()
    local names = { 'LEVEL', 'SEEDS' }
    local sorted = {}
    for name, value in raw_pairs(_G) do
      if type(name) == 'string' and type(value) == 'table' and name:match('^[A-Z][A-Z0-9_]*$')
         and not name:match('^RANDOM_WORDS') and name ~= 'LEVEL' and name ~= 'SEEDS' and not name:match('^BLOOM_') then
        sorted[#sorted + 1] = name
      end
    end
    table.sort(sorted)
    for _, name in raw_ipairs(sorted) do names[#names + 1] = name end
    -- mixed-case global tables with build state (Trans.TRANSFORM)
    names[#names + 1] = 'Trans'
    -- name generator state (namelib.cache persists between levels)
    names[#names + 1] = 'namelib'
    return names
  end
  -- Backend recorder: every gui.add_brush / gui.add_entity argument, as a
  -- tree with sorted keys (same text as the C++ port's BackendText).
  function BLOOM_RECORD_BACKEND(path)
    local log = assert(io.open(path, "wb"))
    local function tree(v)
      local t = type(v)
      if t == 'number' then return number(v) end
      if t == 'string' then return quote(v) end
      if t == 'boolean' then return v and 'true' or 'false' end
      if t ~= 'table' then return quote('<' .. t .. '>') end
      local keys = {}
      for k in raw_pairs(v) do
        local kt = type(k) == 'number' and number(k) or tostring(k)
        keys[#keys + 1] = { kt, k }
      end
      table.sort(keys, function(a, b) return a[1] < b[1] end)
      local parts = {}
      for _, kk in raw_ipairs(keys) do parts[#parts + 1] = quote(kk[1]) .. ':' .. tree(v[kk[2]]) end
      return '{' .. table.concat(parts, ',') .. '}'
    end
    BLOOM_RAW_ADD_BRUSH, BLOOM_RAW_ADD_ENTITY = gui.add_brush, gui.add_entity
    gui.add_brush = function(b) log:write('B ' .. tree(b) .. '\n') return BLOOM_RAW_ADD_BRUSH(b) end
    gui.add_entity = function(e) log:write('E ' .. tree(e) .. '\n') return BLOOM_RAW_ADD_ENTITY(e) end
    BLOOM_BACKEND_LOG = log
  end
  -- pairs() recorder. A key is written as s<string>, n<number>, b<0|1>, or
  -- t<id> for a table that existed in the entry dump, or o<id field> for a
  -- table created afterwards. One line per call: site, then keys in order.
  -- RNG recorder: every gui.random / gui.random_int value with the two
  -- calling lines (caller of the rand.* helper and the helper itself).
  function BLOOM_RECORD_RANDOM(path)
    local log = assert(io.open(path, "wb"))
    BLOOM_RAW_RANDOM, BLOOM_RAW_RANDOM_INT = gui.random, gui.random_int
    local function site(level)
      local info = debug.getinfo(level, 'Sl')
      if not info then return '?' end
      return info.short_src .. ':' .. tostring(info.currentline)
    end
    gui.random = function()
      local v = BLOOM_RAW_RANDOM()
      log:write(string.format('%.17g %s %s\n', v, site(3), site(4)))
      return v
    end
    gui.random_int = function()
      local v = BLOOM_RAW_RANDOM_INT()
      log:write(string.format('%.17g %s %s\n', v, site(3), site(4)))
      return v
    end
    BLOOM_RANDOM_LOG = log
  end
  function BLOOM_RECORD_PAIRS(path)
    local log = assert(io.open(path, "wb"))
    local entry_ids = BLOOM_TABLE_IDS
    local function key_text(k)
      local t = type(k)
      if t == 'string' then return 's' .. k:gsub('[%z\1-\31\\ \127-\255]', function(ch) return string.format('\\%02x', ch:byte()) end) end
      if t == 'number' then return 'n' .. string.format('%.17g', k) end
      if t == 'boolean' then return k and 'b1' or 'b0' end
      if t == 'table' then
        if entry_ids[k] then return 't' .. entry_ids[k] end
        local id = rawget(k, 'id')
        if id ~= nil then return 'o' .. tostring(id) end
        -- cave blobs have no id: use their cell bounding box
        local x1 = rawget(k, 'cx1')
        if x1 ~= nil then return 'c' .. tostring(x1) .. ',' .. tostring(rawget(k, 'cy1')) .. ',' .. tostring(rawget(k, 'cx2')) .. ',' .. tostring(rawget(k, 'cy2')) end
        return 'onil'
      end
      return 'u' .. t
    end
    pairs = function(tab)
      local info = debug.getinfo(2, 'Sl')
      local parts = { info.short_src .. ':' .. tostring(info.currentline) }
      for k in raw_pairs(tab) do parts[#parts + 1] = key_text(k) end
      log:write(table.concat(parts, ' ') .. '\n')
      return raw_pairs(tab)
    end
    BLOOM_PAIRS_LOG = log
  end
'@

if ($Stage -eq 'setup') {
    $probe = $library + @"
  BLOOM_DUMP("$dump", { 'GAME', 'PARAM', 'PREFABS', 'OB_CONFIG', 'GLOBAL_PARAMETERS', 'OB_MODULES' }, {}, false, true)
  os.exit(0)
"@
    $patches = @(@{ File = 'obsidian.lua'; Anchor = '(?m)^  if GAME\.sub_format then\r?$'; Before = $true; Text = $probe })
} else {
    $entry = $library + @"
  do
    BLOOM_DUMP("$dump", BLOOM_BUILD_NAMES(), { LEVEL = LEVEL, SEEDS = SEEDS }, true, true)
"@
    if ($StopAfter) {
        $randomCall = if ($TraceRandom) { "`n    BLOOM_RECORD_RANDOM(`"$randomLog`")" } else { '' }
        $entry += "`n    BLOOM_RECORD_PAIRS(`"$pairsLog`")$randomCall`n    BLOOM_RECORD_BACKEND(`"$backendLog`")`n  end`n"
        $exit = @"
  if BLOOM_RANDOM_LOG then BLOOM_RANDOM_LOG:close() gui.random = BLOOM_RAW_RANDOM gui.random_int = BLOOM_RAW_RANDOM_INT end
  pairs = BLOOM_RAW_PAIRS
  BLOOM_PAIRS_LOG:close()
  BLOOM_BACKEND_LOG:close() gui.add_brush = BLOOM_RAW_ADD_BRUSH gui.add_entity = BLOOM_RAW_ADD_ENTITY
  BLOOM_DUMP("$exitDump", BLOOM_BUILD_NAMES(), { LEVEL = LEVEL, SEEDS = SEEDS }, true, false)
  BLOOM_STOP_EXIT
"@
        $exit = if ($ContinueAfterStop) { $exit.Replace('BLOOM_STOP_EXIT', '') } else { $exit.Replace('BLOOM_STOP_EXIT', 'os.exit(0)') }
        if ($StopAfterCount -gt 1) {
            # counter in a BLOOM_ table, which the dumps leave out
            $exit = "BLOOM_STOP = BLOOM_STOP or { n = 0 } BLOOM_STOP.n = BLOOM_STOP.n + 1 if BLOOM_STOP.n == $StopAfterCount then"+"`n"+$exit+"`nend"
        }
        $entry = $entry.Replace('local raw_pairs, raw_ipairs = pairs, ipairs', 'local raw_pairs, raw_ipairs = pairs, ipairs' + "`n  BLOOM_RAW_PAIRS = pairs")
    } else {
        $entry += "`n    os.exit(0)`n  end`n"
    }
    if ($EntryAt -eq 'make_all' -or $EntryAt -eq 'setup') {
        # one line, so that every pairs() site keeps its line number;
        # 'setup' is the start of ob_build_setup (before the module merge)
        $oneLine = (($entry -split "`n") | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('--') }) -join ' '
        $entryAnchor = if ($EntryAt -eq 'setup') { '(?m)^  ob_build_setup\(\)\r?$' } else { '(?m)^  status = Level_make_all\(\)\r?$' }
        $patches = @(@{ File = 'obsidian.lua'; Anchor = $entryAnchor; Before = $true; SameLine = $true; Text = $oneLine })
    } else {
        $patches = @(@{ File = 'level.lua'; Anchor = '(?m)^function Level_build_it\(LEVEL, SEEDS\)\r?$'; Before = $false; Text = $entry })
    }
    if ($TraceGrower) {
        # Rule selection, failure and application, as in compare_obsidian_v20_primitives.ps1.
        $traces = @(
            @{ From = 'local name = rand.key_by_probs(rules)'; After = 'gui.printf("\nBLOOM_GROWER select %d %s %s\n", R.id, pass, name)' },
            @{ From = 'if try_apply_a_rule(LEVEL) then goto success end'; After = 'gui.printf("\nBLOOM_GROWER miss %d %s %s\n", R.id, pass, name)' },
            @{ From = 'table.insert(LEVEL.prelim_conns, PC)'; After = 'gui.printf("\nBLOOM_GROWER conn %s %s %s %d\n", PC.R1.name, PC.R2.name, PC.kind, #LEVEL.prelim_conns)' },
            @{ From = 'table.kill_elem(LEVEL.prelim_conns, PC)'; After = 'gui.printf("\nBLOOM_GROWER killconn %d\n", #LEVEL.prelim_conns)' },
            @{ From = 'R.is_sub_room = true'; After = 'gui.printf("\nBLOOM_GROWER subroom %s\n", R.name)' },
            @{ From = 'match_or_install_pattern("INSTALL", best.T)'; After = 'gui.printf("\nBLOOM_GROWER apply %d %s %s %d %d %d %d %d\n", R.id, pass, cur_rule.name, best.T.x, best.T.y, best.T.transpose and 1 or 0, best.T.flip_x and 1 or 0, best.T.flip_y and 1 or 0)' }
        )
        foreach ($trace in $traces) {
            $patches += @{ File = 'grower.lua'; Anchor = '(?m)^[ \t]*' + [regex]::Escape($trace.From) + '(?=\r?$)'; Before = $false; SameLine = $true; Text = $trace.After }
        }
    }
    if ($StopAfter) {
        $patches += @{ File = $StopFile; Anchor = '(?m)^[ \t]*' + [regex]::Escape($StopAfter) + '(?=\r?$)'; Before = $false; SameLine = $true; Text = (($exit -split "`n") | ForEach-Object { $_.Trim() } | Where-Object { $_ }) -join ' ' }
    }
}
foreach ($patch in $patches) {
    $path = "$install/scripts/$($patch.File)"
    $source = [IO.File]::ReadAllText($path)
    $anchor = [regex]::new($patch.Anchor)
    if ($anchor.Matches($source).Count -ne 1) { throw "Expected one anchor $($patch.Anchor) in $($patch.File)." }
    $text = $patch.Text
    $before = $patch.Before
    # SameLine keeps every original line number (pairs() sites are file:line).
    $separator = if ($patch.SameLine) { ' ' } else { "`n" }
    $source = $anchor.Replace($source, [Text.RegularExpressions.MatchEvaluator]{
        param($m) if ($before) { $text + $separator + $m.Value } else { $m.Value + $separator + $text } }, 1)
    [IO.File]::WriteAllText($path, $source, [Text.UTF8Encoding]::new($false))
}

foreach ($file in @($dump, $exitDump, $pairsLog, $backendLog)) { if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file } }
$log = Join-Path $output 'obsidian.log'
$wad = Join-Path $output 'export.wad'
$arguments = '--home "{0}" --install "{1}" --log "{2}" --batch "{3}" --load "{4}" --keep' -f $output, $install, $log, $wad, $configPath
$process = Start-Process -FilePath "$install/obsidian.exe" -ArgumentList $arguments -WorkingDirectory $output `
    -WindowStyle Hidden -PassThru -RedirectStandardOutput "$output/stdout.log" -RedirectStandardError "$output/stderr.log"
$null = $process.Handle
if (!$process.WaitForExit(600000)) { Stop-Process -Id $process.Id; throw 'Timed out exporting v20 data.' }
foreach ($file in @($dump) + $(if ($StopAfter) { @($exitDump) } else { @() })) {
    $lines = @(Get-Content -LiteralPath $file -Tail 1)
    if ($lines.Count -ne 1 -or !$lines[0].StartsWith('{"end":')) { throw "Incomplete v20 data export $file." }
    "v20 data export: $file $($lines[0]) SHA-256 $((Get-FileHash -LiteralPath $file).Hash)"
}
if ($StopAfter) { "pairs() calls recorded: $((Get-Content -LiteralPath $pairsLog | Measure-Object -Line).Lines)" }
if ($TraceGrower) {
    $grower = @(Get-Content -LiteralPath $log | Where-Object { $_.StartsWith('BLOOM_GROWER ') })
    [IO.File]::WriteAllLines((Join-Path $output 'v20-grower-trace.log'), [string[]]$grower, [Text.UTF8Encoding]::new($false))
    "Grower trace lines: $($grower.Count)"
}

if ($IncludeOutput) {
    # C++ raw string pieces below the MSVC literal limit. The loader joins them.
    $bytes = [IO.File]::ReadAllText($dump)
    if ($bytes.Contains(')BLOOM"')) { throw 'Delimiter collision in v20 data.' }
    $hash = (Get-FileHash -LiteralPath $dump).Hash
    $builder = [Text.StringBuilder]::new()
    $null = $builder.AppendLine('// SPDX-License-Identifier: GPL-3.0-or-later')
    $null = $builder.AppendLine('// Obsidian v20 cdb1b64dcca39483e1dc78ec9d33b3ef9e0594f3 data state after ob_build_setup')
    $null = $builder.AppendLine('// (doom2/boom reference profile). Upstream GPL-2.0-or-later, used under GPLv3.')
    $null = $builder.AppendLine("// Generated by export_obsidian_v20_data.ps1. Source dump SHA-256 $hash.")
    $piece = 12000
    for ($i = 0; $i -lt $bytes.Length; $i += $piece) {
        $length = [Math]::Min($piece, $bytes.Length - $i)
        $null = $builder.AppendLine('R"BLOOM(' + $bytes.Substring($i, $length) + ')BLOOM",')
    }
    $destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($IncludeOutput)
    [IO.File]::WriteAllText($destination, $builder.ToString(), [Text.UTF8Encoding]::new($false))
    "C++ data: $destination"
}
