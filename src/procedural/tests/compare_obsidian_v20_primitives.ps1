# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [string]$Reference = 'build-phase127-reference/portable',
    [string]$NativeTest = 'build-procedural-tests/Release/obsidian_v20_tests.exe',
    [string]$Configuration = 'build-phase128-reference/12345/settings.cfg',
    [string]$OutputDirectory = 'build-phase129-reference/fit-comparison',
    [string]$GrammarOutput,
    [string]$GrowerTraceOutput,
    [string]$StairPrefabOutput,
    [string]$StairMatchOutput
)
$ErrorActionPreference = 'Stop'
$referencePath = (Resolve-Path -LiteralPath $Reference).Path
$testPath = (Resolve-Path -LiteralPath $NativeTest).Path
$configPath = (Resolve-Path -LiteralPath $Configuration).Path
$output = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$install = Join-Path $output 'portable'
if (!(Test-Path -LiteralPath "$install/obsidian.exe")) {
    Copy-Item -LiteralPath $referencePath -Destination $install -Recurse
}
if ((Get-FileHash -LiteralPath "$install/obsidian.exe").Hash -ne
    (Get-FileHash -LiteralPath "$referencePath/obsidian.exe").Hash) {
    throw 'The copied Obsidian binary differs from the reference.'
}
if (@($GrammarOutput,$GrowerTraceOutput,$StairPrefabOutput | Where-Object { $_ }).Count -gt 1) {
    throw 'Choose one reference probe per run.'
}
if ($StairMatchOutput -and !$StairPrefabOutput) { throw 'Stair matches require a stair catalog probe.' }
if ($GrammarOutput -or $GrowerTraceOutput -or $StairPrefabOutput) {
    $pins = @{
        'obsidian.exe' = '1465F924585190DA4CCD5845E89B50AE6355B15C558594E3811392C623FC7BB1'
        'scripts/shapes.lua' = 'EF5EA60CDBC230F68C843B0EFB87FD42643FBC262398F7F58D8C0899158A8F3E'
        'scripts/grower.lua' = '3B9F47937AB260D867AD0F37C1BE5418BAE3D6BE948F45E176898A6C061FCFDD'
        'scripts/prefab.lua' = 'B043FF9C5524DFF0461E230B2AB5FF716FDB4A280E1AFE6AFAB751F7FB124154'
    }
    foreach ($file in $pins.Keys) {
        if ((Get-FileHash -LiteralPath "$referencePath/$file").Hash -ne $pins[$file]) {
            throw "Wrong v20 reference for $file."
        }
    }
}

$probe = @'
  local cases = {
    { 64, 96, "stretch" }, { 64, 80, "left" }, { 64, 80, "right" },
    { 64, 80, "frame" }, { 80, 128, { 8, 24, 40, 72 } },
    { 64, 32, "stretch" }, { 64, 64.5, "stretch" },
  }
  local points = { -8, 0, 0.5, 1, 8, 16, 24, 32, 40, 56, 63, 63.5, 64, 72, 80, 88 }
  for i, case in ipairs(cases) do
    local groups = Fab_expansion_groups(case[3], "x", case[2], case[1], {})
    for _, point in ipairs(points) do
      gui.printf("BLOOM_V20_FIT %d %.17g %.17g\n", i, point, Trans.remap_coord(groups, point))
    end
  end
  local transform = {
    mirror_x = 32, scale_x = 1.25, scale_y = 0.5, scale_z = 2,
    add_x = 64, add_y = -16, add_z = 8,
    groups_x = Fab_expansion_groups("stretch", "x", 128, 64, {}),
    groups_z = Fab_expansion_groups("stretch", "z", 32, 64, {}),
  }
  for _, angle in ipairs({ 0, 90, 180, -90, 22.5 }) do
    transform.rotate = angle
    Trans.set(transform)
    local x, y = Trans.apply_xy(8, 32)
    gui.printf("BLOOM_V20_TRANS %.17g %.17g %.17g %.17g\n", angle, x, y, Trans.apply_z(40))
    Trans.clear()
  end
  for group = 1, 2 do
    for _, shape in ipairs({ "I", "L", "T", "P" }) do
      local name = "HALL_" .. group .. "_GROW_" .. shape .. "1"
      local rule = assert(SHAPES.OBSIDIAN[name])
      local link = rule.focal_points.link
      local area = rule.focal_points[1]
      local signature = string.format("%s %s %d %d %d %s %d,%d %d,%d",
        name, rule.pass, rule.prob, rule.prob_skew or -1,
        (rule.hallway and rule.hallway.keep_shape_prob) or -1,
        table.concat(rule.structure, "|"), link.gx, link.gy, area.gx, area.gy)
      for y = 1, rule.input.h do
        for x = 1, rule.input.w do
          local meta = rule["link" .. x .. "_" .. y]
          if meta then
            signature = signature .. string.format(" %d,%d,%d", x, y, meta.dest_dir)
          end
        end
      end
      for _, part in ipairs(rule.rects or {}) do
        signature = signature .. string.format(" %s:%d,%d,%d,%d,%d,%d,%d",
          part.kind, part.x1, part.y1, part.x2, part.y2, part.from_dir or -1,
          part.dest_dir or -1, part.keep_shape_prob or -1)
      end
      gui.printf("BLOOM_V20_HALL %s\n", signature)
    end
  end
  for _, name in ipairs({ "ROOT_1", "ROOT_3", "ROOT_4", "ROOT_L1", "ROOT_T2", "ROOT_LIQUID_1A", "ROOT_LIQUID_1B" }) do
    local rule = assert(SHAPES.OBSIDIAN[name])
    local signature = string.format("%s %d %s %s %d", name, rule.prob,
      table.concat(rule.structure, "|"), (rule.auxiliary and rule.auxiliary.pass) or "-",
      rule.cage_mode == "fancy" and 1 or 0)
    for _, diagonal in ipairs(rule.diagonals or {}) do
      signature = signature .. " " .. diagonal
    end
    for _, key in ipairs({ "symmetry", "symmetry2" }) do
      local sym = rule.new_room and rule.new_room[key]
      if sym then
        signature = signature .. string.format(" %s:%d,%d,%d,%d,%d,%d",
          sym.kind, sym.x, sym.y, sym.x2 or 0, sym.y2 or 0, sym.dir or 0, sym.w or 1)
      end
    end
    gui.printf("BLOOM_V20_ROOT %s\n", signature)
  end
  for i = 1, 4 do
    local name = "SPROUT_DIRECT_" .. i
    local rule = assert(SHAPES.OBSIDIAN[name])
    local edge = rule.new_room.conn
    gui.printf("BLOOM_V20_SPROUT %s %d %s %d,%d,%d,%d\n",
      name, rule.prob, table.concat(rule.structure, "|"), edge.x, edge.y, edge.dir, edge.w)
  end
'@
if ($GrammarOutput -or $StairPrefabOutput) {
    $catalogProbe = @'

  do
    local separately_exported = { input=true, output=true, structure=true, diagonals=true, name=true, pass=true }
    local function quote(s)
      return '"' .. s:gsub('[%z\1-\31\\"]', function(ch)
        if ch == '"' or ch == '\\' then return '\\' .. ch end
        return string.format('\\u%04x', ch:byte())
      end) .. '"'
    end
    local function encode(value, nested)
      local t = type(value)
      if t == 'string' then return quote(value) end
      if t == 'boolean' then return tostring(value) end
      if t == 'number' then return string.format('%.17g', value) end
      assert(t == 'table', 'Unexpected grammar value: ' .. t)
      local result = {}
      local array = #value > 0
      local count = 0
      for k in pairs(value) do
        count = count + 1
        if type(k) ~= 'number' or k < 1 or k > #value or k ~= math.floor(k) then array = false end
      end
      if array and count == #value then
        for i, child in ipairs(value) do result[i] = encode(child, true) end
        return '[' .. table.concat(result, ',') .. ']'
      end
      for k, child in pairs(value) do
        if nested or not separately_exported[k] then
          result[#result + 1] = quote(tostring(k)) .. ':' .. encode(child, true)
        end
      end
      table.sort(result)
      return '{' .. table.concat(result, ',') .. '}'
    end
    if BLOOM_EXPORT_GRAMMAR then
    for _, grammarName in ipairs({ 'OBSIDIAN', 'BOXES_OF_DEATH' }) do
      local count = 0
      for name, rule in pairs(assert(SHAPES[grammarName])) do
        local data = encode(rule, false)
        gui.printf("BLOOM_GRAMMAR %s;%s;%s;%s;%s;%s\n", grammarName, name, rule.pass,
          table.concat(rule.structure, '|'), table.concat(rule.diagonals or {}, '|'), data)
        count = count + 1
      end
      gui.printf("BLOOM_GRAMMAR_COUNT %s %d\n", grammarName, count)
    end
    else
      assert(OB_CONFIG.game == "doom2" and OB_CONFIG.port == "boom")
      local count = 0
      local stairLevel = table.copy(LEVEL)
      stairLevel.PREFABS = {}
      for name, def in pairs(LEVEL.PREFABS) do
        if def.kind == "stairs" then
          local data = table.copy(def)
          data.use_prob = nil
          gui.printf("\nBLOOM_STAIR_PREFAB %s;%s\n", name, encode(data, false))
          gui.printf("\nBLOOM_STAIR_ORACLE state %s %.17g %d\n", name, def.use_prob, def.rank or 0)
          stairLevel.PREFABS[name] = table.copy(def)
          count = count + 1
        end
      end
      gui.printf("\nBLOOM_STAIR_COUNT %d\n", count)
      gui.printf("\nBLOOM_STAIR_ORACLE profile %s %d %d\n", STYLE.steepness,
        PARAM.bool_fab_match_theme ~= 0 and 1 or 0, PARAM.teleporters ~= "none" and 1 or 0)
      local queries = {
        {"building","tech",1,1,"I"}, {"building","tech",2,1,"I"},
        {"building","tech",2,2,"I"}, {"building","tech",3,2,"I"},
        {"building","hell",2,2,"I"}, {"building","urban",2,2,"I"},
        {"building","deimos",3,1,"I"}, {"building","flesh",3,3,"I"},
        {"outdoor","tech",2,2,"I"}, {"park","tech",2,2,"I"},
        {"cave","hell",2,1,"I"}, {"building","tech",1,1,"L"},
        {"building","egypt",3,2,"L"}, {"building","urban",4,4,"I"},
      }
      for id, case in ipairs(queries) do
        stairLevel.theme_name = case[2]
        local req = {kind="stairs", where="seeds", env=case[1], seed_w=case[3], seed_h=case[4], shape=case[5]}
        gui.printf("\nBLOOM_STAIR_ORACLE query %d %s %s %d %d %s\n", id, case[1], case[2], case[3], case[4], case[5])
        local matches = Fab_find_matches(stairLevel, req, { rank=0 })
        for name, weight in pairs(matches) do
          gui.printf("\nBLOOM_STAIR_ORACLE match %d %s %.17g\n", id, name, weight)
        end
      end
    end
  end
'@
    $probe += $catalogProbe.Replace('BLOOM_EXPORT_GRAMMAR', $(if ($GrammarOutput) {'true'} else {'false'}))
}
$level = [IO.File]::ReadAllText("$referencePath/scripts/level.lua")
$anchor = [regex]::new('(?m)^function Level_build_it\(LEVEL, SEEDS\)\r?$')
if ($anchor.Matches($level).Count -ne 1) {
    throw 'Expected one Level_build_it definition in the original reference.'
}
$instrumented = $anchor.Replace($level, [Text.RegularExpressions.MatchEvaluator]{
    param($match) $match.Value + "`n" + $probe
}, 1)
[IO.File]::WriteAllText("$install/scripts/level.lua", $instrumented, [Text.UTF8Encoding]::new($false))

$grower = [IO.File]::ReadAllText("$referencePath/scripts/grower.lua")
if ($GrowerTraceOutput) {
    $hooks = @(
        @{ From = 'local name = rand.key_by_probs(rules)'; After = 'gui.printf("\nBLOOM_GROWER select %d %s %s\n", R.id, pass, name)' },
        @{ From = 'if try_apply_a_rule(LEVEL) then goto success end'; After = 'gui.printf("\nBLOOM_GROWER miss %d %s %s\n", R.id, pass, name)' },
        @{ From = 'match_or_install_pattern("INSTALL", best.T)'; After = 'gui.printf("\nBLOOM_GROWER apply %d %s %s %d %d %d %d %d\n", R.id, pass, cur_rule.name, best.T.x, best.T.y, best.T.transpose and 1 or 0, best.T.flip_x and 1 or 0, best.T.flip_y and 1 or 0)' }
    )
    foreach ($hook in $hooks) {
        if ([regex]::Matches($grower, [regex]::Escape($hook.From)).Count -ne 1) {
            throw "Unexpected v20 trace anchor $($hook.From)."
        }
        $grower = $grower.Replace($hook.From, $hook.From + "`n    " + $hook.After)
    }
}
[IO.File]::WriteAllText("$install/scripts/grower.lua", $grower, [Text.UTF8Encoding]::new($false))

$log = Join-Path $output 'obsidian.log'
$wad = Join-Path $output 'oracle.wad'
$referenceArgs = '--home "{0}" --install "{1}" --log "{2}" --batch "{3}" --load "{4}" --keep' -f
    $output, $install, $log, $wad, $configPath
$process = Start-Process -FilePath "$install/obsidian.exe" -ArgumentList $referenceArgs -WorkingDirectory $output `
    -WindowStyle Hidden -PassThru -RedirectStandardOutput "$output/stdout.log" -RedirectStandardError "$output/stderr.log"
$null = $process.Handle
if (!$process.WaitForExit(90000)) {
    Stop-Process -Id $process.Id
    throw 'Timed out in the reference probe.'
}
if ($process.ExitCode -ne 0) { throw "Reference probe exited with $($process.ExitCode)." }

if ($StairPrefabOutput) {
    $all = @(Get-Content -LiteralPath $log)
    $records = @($all | Where-Object { $_.StartsWith('BLOOM_STAIR_PREFAB ') })
    $counts = @($all | Where-Object { $_.StartsWith('BLOOM_STAIR_COUNT ') })
    if ($counts.Count -ne 1 -or $records.Count -eq 0 -or $counts[0] -cne "BLOOM_STAIR_COUNT $($records.Count)") {
        throw 'Incomplete v20 stair prefab reference.'
    }
    $header = @(
        '// SPDX-License-Identifier: GPL-3.0-or-later',
        '// Obsidian v20 Doom stair prefab definitions for Doom II/Boom.',
        '// cdb1b64dcca39483e1dc78ec9d33b3ef9e0594f3, games/doom/fabs/stairs/',
        '// See OBSIDIAN_AUDIT.md for provenance. No prefab WAD data included.',
        '// Generated by compare_obsidian_v20_primitives.ps1 -StairPrefabOutput.'
    )
    $rows = foreach ($record in $records) {
        $fields = $record.Substring('BLOOM_STAIR_PREFAB '.Length) -split ';',2
        if ($fields.Count -ne 2 -or $fields[1] -notmatch '^\{.*\}$' -or
            ($fields | Where-Object { $_.Contains(')BLOOM"') })) {
            throw "Invalid stair prefab record for $($fields[0])."
        }
        '{' + (($fields | ForEach-Object { 'R"BLOOM(' + $_ + ')BLOOM"' }) -join ', ') + '},'
    }
    $destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($StairPrefabOutput)
    [IO.File]::WriteAllLines($destination, [string[]]($header + $rows), [Text.UTF8Encoding]::new($false))
    if ($StairMatchOutput) {
        $matchFile = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($StairMatchOutput)
        $matches = @($all | Where-Object { $_.StartsWith('BLOOM_STAIR_ORACLE ') })
        [IO.File]::WriteAllLines($matchFile, [string[]]$matches, [Text.UTF8Encoding]::new($false))
    }
    $counts
    return
}

if ($GrowerTraceOutput) {
    $events = @(Get-Content -LiteralPath $log | Where-Object { $_.StartsWith('BLOOM_GROWER ') })
    $selected = @($events | Where-Object { $_.StartsWith('BLOOM_GROWER select ') }).Count
    $applied = @($events | Where-Object { $_.StartsWith('BLOOM_GROWER apply ') }).Count
    $missed = @($events | Where-Object { $_.StartsWith('BLOOM_GROWER miss ') }).Count
    $stopped = @($events | Where-Object { $_ -like 'BLOOM_GROWER select * STOP' }).Count
    if ($applied -eq 0 -or $selected -ne $applied + $missed + $stopped) {
        throw "Incomplete Grower trace with $selected selections and $applied applications."
    }
    for ($i = 0; $i -lt $events.Count; $i++) {
        $selection = $events[$i] -split ' '
        if ($selection[1] -cne 'select') { throw "Expected a Grower selection at event $i." }
        if ($selection[4] -ceq 'STOP') { continue }
        $i++
        $result = $events[$i] -split ' '
        if ($result[1] -cnotin @('apply','miss') -or
            ($result[2..4] -join ' ') -cne ($selection[2..4] -join ' ')) {
            throw "Mismatched Grower selection and outcome at event $i."
        }
    }
    $destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GrowerTraceOutput)
    [IO.File]::WriteAllLines($destination, [string[]]$events, [Text.UTF8Encoding]::new($false))
    "Grower v20: $selected selections, $applied applied, $missed misses, $stopped stops"
    return
}

if ($GrammarOutput) {
    $all = @(Get-Content -LiteralPath $log)
    $records = @($all | Where-Object { $_.StartsWith('BLOOM_GRAMMAR ') })
    $counts = @($all | Where-Object { $_.StartsWith('BLOOM_GRAMMAR_COUNT ') })
    if ($counts.Count -ne 2 -or $records.Count -ne 842 -or
        'BLOOM_GRAMMAR_COUNT OBSIDIAN 728' -cnotin $counts -or
        'BLOOM_GRAMMAR_COUNT BOXES_OF_DEATH 114' -cnotin $counts) {
        throw 'Incomplete grammar reference.'
    }
    $header = @(
        '// SPDX-License-Identifier: GPL-3.0-or-later',
        '// Obsidian v20 cdb1b64dcca39483e1dc78ec9d33b3ef9e0594f3, scripts/shapes.lua and scripts/grower.lua.',
        '// Copyright (C) 2015-2017 Andrew Apted and 2018-2022 MsrSgtShooterPerson.',
        '// Upstream GPL-2.0-or-later, distributed under its GPLv3 option.',
        '// Generated by compare_obsidian_v20_primitives.ps1 -GrammarOutput.'
    )
    $rows = foreach ($record in $records) {
        $fields = $record.Substring('BLOOM_GRAMMAR '.Length) -split ';',6
        if ($fields.Count -ne 6 -or $fields[5] -notmatch '^\{.*\}$' -or
            ($fields | Where-Object { $_.Contains(')BLOOM"') })) {
            throw "Invalid grammar record for $($fields[1])."
        }
        '{' + (($fields | ForEach-Object { 'R"BLOOM(' + $_ + ')BLOOM"' }) -join ', ') + '},'
    }
    $destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GrammarOutput)
    [IO.File]::WriteAllLines($destination, [string[]]($header + $rows), [Text.UTF8Encoding]::new($false))
    $counts
    return
}

$referenceLines = @(Get-Content -LiteralPath $log | Where-Object { $_ -match '^BLOOM_V20_(FIT|TRANS|HALL|ROOT|SPROUT) ' })
$nativeLines = @(& $testPath --reference-points)
if ($LASTEXITCODE -ne 0 -or $referenceLines.Count -ne 136 -or $nativeLines.Count -ne 136) {
    throw "Expected 136 records from each executable. Reference $($referenceLines.Count), native $($nativeLines.Count)."
}
$nativeLines | Set-Content -LiteralPath "$output/native.log" -Encoding ASCII
$numbers = [Globalization.CultureInfo]::InvariantCulture
for ($i = 0; $i -lt $referenceLines.Count; $i++) {
    if ($referenceLines[$i] -match '^BLOOM_V20_(HALL|ROOT|SPROUT) ') {
        if ($referenceLines[$i] -cne $nativeLines[$i]) {
            throw "First differing rule. Original $($referenceLines[$i]). Native $($nativeLines[$i])."
        }
        continue
    }
    $original = $referenceLines[$i].Trim() -split '\s+'
    $native = $nativeLines[$i].Trim() -split '\s+'
    if ($original.Count -ne $native.Count -or $original[0] -cne $native[0]) {
        throw "Trace diverged at record $($i + 1)."
    }
    for ($column = 1; $column -lt $original.Count; $column++) {
        $a = [double]::Parse($original[$column], $numbers)
        $b = [double]::Parse($native[$column], $numbers)
        if ([math]::Abs($a - $b) -gt 1e-12) {
            throw "First differing record $($i + 1). Original $($referenceLines[$i]). Native $($nativeLines[$i])."
        }
    }
}
'PASS: 112 fit points, 5 transforms, 8 hallway rules, 7 root rules and 4 direct sprouts match Obsidian v20'
