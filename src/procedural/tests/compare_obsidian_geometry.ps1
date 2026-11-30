# SPDX-License-Identifier: GPL-3.0-or-later
param([Parameter(Mandatory)][string[]]$Wad,[string]$PreviewDirectory)
$ErrorActionPreference='Stop'
if ($PreviewDirectory) { $preview=(New-Item -ItemType Directory -Force $PreviewDirectory).FullName }
foreach ($file in $Wad) {
    $data=[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $file).Path)
    $count=[BitConverter]::ToInt32($data,4)
    $dir=[BitConverter]::ToInt32($data,8)
    if ([Text.Encoding]::ASCII.GetString($data,0,4) -ne 'PWAD' -or $count -lt 1 -or $dir+16*$count -gt $data.Length) {
        throw "Invalid PWAD $file"
    }
    $lumps=@{}
    $map=''
    for ($i=0;$i -lt $count;$i++) {
        $p=$dir+16*$i
        $name=[Text.Encoding]::ASCII.GetString($data,$p+8,8).Trim([char]0)
        if ($name -match '^(MAP[0-9]+|BPR[0-9]+)$') {
            if ($map) { break }
            $map=$name
        } elseif ($map) {
            $lumps[$name]=@([BitConverter]::ToInt32($data,$p),[BitConverter]::ToInt32($data,$p+4))
            if ($name -eq 'ENDMAP') { break }
        }
    }
    if (!$map) { throw "No map in $file" }
    $vertices=[Collections.Generic.List[object]]::new()
    $lines=[Collections.Generic.List[object]]::new()
    $sideOwners=[Collections.Generic.List[int]]::new()
    $floors=@()
    $wallTextures=@()
    $floorTextures=@()
    if ($lumps.ContainsKey('TEXTMAP')) {
        $pos,$size=$lumps['TEXTMAP']
        $text=[Text.Encoding]::ASCII.GetString($data,$pos,$size)
        foreach($v in [regex]::Matches($text,'(?s)\bvertex\s*\{\s*x\s*=\s*(-?[\d.]+);\s*y\s*=\s*(-?[\d.]+);')) {
            $vertices.Add(@([double]$v.Groups[1].Value,[double]$v.Groups[2].Value))
        }
        foreach($l in [regex]::Matches($text,'(?s)\blinedef\s*\{[^}]*?\bv1\s*=\s*(\d+);\s*v2\s*=\s*(\d+);[^}]*\}')) {
            $front=[regex]::Match($l.Value,'\bsidefront\s*=\s*(\d+)')
            $back=[regex]::Match($l.Value,'\bsideback\s*=\s*(\d+)')
            $lines.Add(@([int]$l.Groups[1].Value,[int]$l.Groups[2].Value,($l.Value -match 'twosided\s*=\s*true'),
                [int]$front.Groups[1].Value,$(if($back.Success){[int]$back.Groups[1].Value}else{-1})))
        }
        foreach($side in [regex]::Matches($text,'\bsidedef\s*\{[^}]*?\bsector\s*=\s*(\d+);')) {
            $sideOwners.Add([int]$side.Groups[1].Value)
        }
        $sectors = [regex]::Matches($text,'\bsector\s*\{[^}]*?\bheightfloor\s*=\s*(-?\d+);')
        $things = [regex]::Matches($text,'\bthing\s*\{').Count
        $floors = @($sectors | ForEach-Object { $_.Groups[1].Value })
        $wallTextures = @([regex]::Matches($text,'\btexture(?:middle|top|bottom)\s*=\s*"([^"-][^"]*)"') |
            ForEach-Object { $_.Groups[1].Value })
        $floorTextures = @([regex]::Matches($text,'\btexturefloor\s*=\s*"([^"]+)"') |
            ForEach-Object { $_.Groups[1].Value })
        $sectorCount = $sectors.Count
    } else {
        $pos,$size=$lumps['VERTEXES']
        for ($v=$pos;$v -lt $pos+$size;$v+=4) {
            $vertices.Add(@([BitConverter]::ToInt16($data,$v),[BitConverter]::ToInt16($data,$v+2)))
        }
        $pos,$size=$lumps['LINEDEFS']
        $hexen=$lumps.ContainsKey('BEHAVIOR')
        $stride=if($hexen){16}else{14}
        for($l=$pos;$l -lt $pos+$size;$l+=$stride) {
            $front=[BitConverter]::ToUInt16($data,$l+$stride-4)
            $back=[BitConverter]::ToUInt16($data,$l+$stride-2)
            $lines.Add(@([BitConverter]::ToUInt16($data,$l),[BitConverter]::ToUInt16($data,$l+2),
                ($back -ne 65535),$front,$(if($back -ne 65535){$back}else{-1})))
        }
        $pos,$size=$lumps['SECTORS']
        $sectorCount=$size/26
        for($s=$pos;$s -lt $pos+$size;$s+=26) { $floors += [BitConverter]::ToInt16($data,$s) }
        for($s=$pos;$s -lt $pos+$size;$s+=26) { $floorTextures += [Text.Encoding]::ASCII.GetString($data,$s+4,8).Trim([char]0) }
        $pos,$size=$lumps['SIDEDEFS']
        for($s=$pos;$s -lt $pos+$size;$s+=30) {
            $sideOwners.Add([BitConverter]::ToUInt16($data,$s+28))
            foreach($offset in 4,12,20) {
                $name=[Text.Encoding]::ASCII.GetString($data,$s+$offset,8).Trim([char]0)
                if($name -and $name -ne '-') { $wallTextures += $name }
            }
        }
        $things=$lumps['THINGS'][1]/$(if($hexen){20}else{10})
    }
    $diagonals=0
    $twoSided=0
    $neighbors=[Collections.Generic.HashSet[string]]::new()
    $roots=[int[]](0..($sectorCount-1))
    $components=$sectorCount
    if (!$vertices.Count -or !$lines.Count -or !$sectorCount) { throw "Unsupported or empty geometry in $file" }
    $colors=@('#cfd6df','#617780','#eca552')
    $paths=@(0..2 | ForEach-Object { [Text.StringBuilder]::new() })
    $minX=$minY=[double]::PositiveInfinity
    $maxX=$maxY=[double]::NegativeInfinity
    foreach($line in $lines) {
        $a=$vertices[$line[0]]
        $b=$vertices[$line[1]]
        $diagonal=$a[0] -ne $b[0] -and $a[1] -ne $b[1]
        if($diagonal) { $diagonals++ }
        if($line[2]) {
            $twoSided++
            if($line[3] -ge 0 -and $line[4] -ge 0 -and $line[3] -lt $sideOwners.Count -and $line[4] -lt $sideOwners.Count){
                $one=$sideOwners[$line[3]]
                $other=$sideOwners[$line[4]]
                if($one -ne $other -and $neighbors.Add("$([Math]::Min($one,$other))/$([Math]::Max($one,$other))")) {
                    while($roots[$one] -ne $one){ $one=$roots[$one] }
                    while($roots[$other] -ne $other){ $other=$roots[$other] }
                    if($one -ne $other){ $roots[$one]=$other; $components-- }
                }
            }
        }
        $minX=[Math]::Min($minX,[Math]::Min($a[0],$b[0]))
        $minY=[Math]::Min($minY,[Math]::Min(-$a[1],-$b[1]))
        $maxX=[Math]::Max($maxX,[Math]::Max($a[0],$b[0]))
        $maxY=[Math]::Max($maxY,[Math]::Max(-$a[1],-$b[1]))
        if($PreviewDirectory) {
            $style=if($diagonal){2}elseif($line[2]){1}else{0}
            $segment=[string]::Format([Globalization.CultureInfo]::InvariantCulture,'M{0},{1}L{2},{3}',
                [object[]]@($a[0],-$a[1],$b[0],-$b[1]))
            $null=$paths[$style].Append($segment)
        }
    }
    if($PreviewDirectory) {
        $x=[Math]::Floor($minX)-48
        $y=[Math]::Floor($minY)-48
        $width=[Math]::Ceiling($maxX)-$x+48
        $height=[Math]::Ceiling($maxY)-$y+48
        $svg=@("<svg xmlns=`"http://www.w3.org/2000/svg`" viewBox=`"$x $y $width $height`">",
            "<rect x=`"$x`" y=`"$y`" width=`"$width`" height=`"$height`" fill=`"#161d23`"/>")
        for($i=0;$i -lt $paths.Count;$i++) {
            $svg+="<path fill=`"none`" stroke=`"$($colors[$i])`" stroke-width=`"3`" d=`"$($paths[$i])`"/>"
        }
        $svg+='</svg>'
        $stem=[IO.Path]::GetFileNameWithoutExtension($file)
        $svg | Set-Content -LiteralPath "$preview/$stem.svg" -Encoding UTF8
    }
    [pscustomobject]@{
        File=Split-Path -Leaf $file
        Map=$map
        Vertices=$vertices.Count
        Lines=$lines.Count
        Diagonals=$diagonals
        TwoSided=$twoSided
        Sectors=$sectorCount
        SectorLinks=$neighbors.Count
        SectorCycles=$neighbors.Count-$sectorCount+$components
        Heights=@($floors | Sort-Object -Unique).Count
        Width=$maxX-$minX
        Depth=$maxY-$minY
        Things=$things
        WallTextures=@($wallTextures | Sort-Object -Unique).Count
        FloorTextures=@($floorTextures | Sort-Object -Unique).Count
    }
}
