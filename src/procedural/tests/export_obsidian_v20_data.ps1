# SPDX-License-Identifier: GPL-3.0-or-later
# Test-only extractor. Runs the official Obsidian v20 portable with an injected
# probe at the end of ob_build_setup and dumps every data table reachable from
# GAME, PARAM, PREFABS, OB_CONFIG and GLOBAL_PARAMETERS as JSON lines, keeping the
# exact pairs() order of each table, shared table identity and the source
# location of every function. The engine never runs Lua: the dump is converted
# into C++ data by the -IncludeOutput option.
param(
    [string]$Reference = 'build-phase127-reference/portable',
    [string]$Configuration = 'build-phase128-reference/12345/settings.cfg',
    [string]$OutputDirectory = 'build-phase129-reference/data-export',
    [string]$IncludeOutput
)
$ErrorActionPreference = 'Stop'
$referencePath = (Resolve-Path -LiteralPath $Reference).Path
$configPath = (Resolve-Path -LiteralPath $Configuration).Path
$output = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$install = Join-Path $output 'portable'
if (Test-Path -LiteralPath $install) { Remove-Item -LiteralPath $install -Recurse -Force }
Copy-Item -LiteralPath $referencePath -Destination $install -Recurse
$pin = '1465F924585190DA4CCD5845E89B50AE6355B15C558594E3811392C623FC7BB1'
if ((Get-FileHash -LiteralPath "$install/obsidian.exe").Hash -ne $pin) { throw 'Unexpected Obsidian binary.' }

$dump = (Join-Path $output 'v20-data.jsonl').Replace('\', '/')
$probe = @'
  do
    local out = assert(io.open("BLOOM_DUMP_PATH", "wb"))
    local ids, queue, head, next_id = {}, {}, 1, 0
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
    local roots = {
      GAME = GAME, PARAM = PARAM, PREFABS = PREFABS, OB_CONFIG = OB_CONFIG,
      GLOBAL_PARAMETERS = GLOBAL_PARAMETERS, OB_MODULES = OB_MODULES,
    }
    local root_line = {}
    for _, name in ipairs({ 'GAME', 'PARAM', 'PREFABS', 'OB_CONFIG', 'GLOBAL_PARAMETERS', 'OB_MODULES' }) do
      root_line[#root_line + 1] = quote(name) .. ':' .. encode(roots[name])
    end
    out:write('{"roots":{' .. table.concat(root_line, ',') .. '}}\n')
    while head <= #queue do
      local tab = queue[head]
      head = head + 1
      local parts = {}
      for k, v in pairs(tab) do
        parts[#parts + 1] = encode(k)
        parts[#parts + 1] = encode(v)
      end
      local mt = getmetatable(tab)
      local line = '{"id":' .. ids[tab] .. ',"kv":[' .. table.concat(parts, ',') .. ']'
      if mt then line = line .. ',"mt":' .. encode(mt) end
      out:write(line .. '}\n')
    end
    local modules = {}
    for index, mod in ipairs(GAME.modules) do
      local hooks = {}
      for name, func in pairs(mod.hooks or {}) do hooks[#hooks + 1] = quote(name) .. ':' .. encode(func) end
      modules[#modules + 1] = '{"index":' .. index .. ',"name":' .. quote(tostring(mod.name)) ..
        ',"priority":' .. encode(mod.priority or 50) .. ',"hooks":{' .. table.concat(hooks, ',') .. '}}'
    end
    out:write('{"modules":[' .. table.concat(modules, ',') .. ']}\n')
    out:write('{"end":' .. next_id .. '}\n')
    out:close()
    gui.printf("\nBLOOM_DATA_EXPORT %d tables\n", next_id)
    os.exit(0)
  end
'@
$probe = $probe.Replace('BLOOM_DUMP_PATH', $dump)

$scriptPath = "$install/scripts/obsidian.lua"
$source = [IO.File]::ReadAllText($scriptPath)
$anchor = [regex]::new('(?m)^  if GAME\.sub_format then\r?$')
if ($anchor.Matches($source).Count -ne 1) { throw 'Expected one sub_format anchor in ob_build_setup.' }
$source = $anchor.Replace($source, [Text.RegularExpressions.MatchEvaluator]{ param($m) $probe + "`n" + $m.Value }, 1)
[IO.File]::WriteAllText($scriptPath, $source, [Text.UTF8Encoding]::new($false))

if (Test-Path -LiteralPath $dump) { Remove-Item -LiteralPath $dump }
$log = Join-Path $output 'obsidian.log'
$wad = Join-Path $output 'export.wad'
$arguments = '--home "{0}" --install "{1}" --log "{2}" --batch "{3}" --load "{4}" --keep' -f $output, $install, $log, $wad, $configPath
$process = Start-Process -FilePath "$install/obsidian.exe" -ArgumentList $arguments -WorkingDirectory $output `
    -WindowStyle Hidden -PassThru -RedirectStandardOutput "$output/stdout.log" -RedirectStandardError "$output/stderr.log"
$null = $process.Handle
if (!$process.WaitForExit(180000)) { Stop-Process -Id $process.Id; throw 'Timed out exporting v20 data.' }
$lines = @(Get-Content -LiteralPath $dump -Tail 2)
if ($lines.Count -ne 2 -or !$lines[1].StartsWith('{"end":')) { throw 'Incomplete v20 data export.' }
$hash = (Get-FileHash -LiteralPath $dump).Hash
"v20 data export: $($lines[1]) SHA-256 $hash"

if ($IncludeOutput) {
    # C++ raw string pieces below the MSVC literal limit. The loader joins them.
    $bytes = [IO.File]::ReadAllText($dump)
    if ($bytes.Contains(')BLOOM"')) { throw 'Delimiter collision in v20 data.' }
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
