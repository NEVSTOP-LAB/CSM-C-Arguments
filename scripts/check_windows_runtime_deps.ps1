<#
.SYNOPSIS
Check that a Windows shared library only imports system DLLs and declares the
Vista+ (6.0) PE subsystem/OS version.

.DESCRIPTION
The library is loaded into third-party processes (LabVIEW, Python, C#) without
installing a VC++ redistributable, so it must not import libgcc/libwinpthread,
VCRUNTIME, UCRT or api-ms-win-crt DLLs. Allowed imports default to KERNEL32.dll
and msvcrt.dll, both shipped with Windows.

.PARAMETER Path
One or more DLL files to check.

.PARAMETER AllowedImports
Allowed import names, case-insensitive. Defaults to kernel32.dll, msvcrt.dll.

.PARAMETER MinSubsystemVersion
Minimum PE subsystem and OS version. Defaults to 6.0 (Windows Vista).
#>
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string[]]$Path,
    [string[]]$AllowedImports = @('kernel32.dll', 'msvcrt.dll'),
    [version]$MinSubsystemVersion = [version]'6.0'
)

$ErrorActionPreference = 'Stop'

function Get-PeInfo {
    param([Parameter(Mandatory = $true)][string]$File)

    $bytes = [System.IO.File]::ReadAllBytes($File)
    if ($bytes.Length -lt 0x40 -or $bytes[0] -ne 0x4D -or $bytes[1] -ne 0x5A) {
        throw "not a PE file: $File"
    }
    $peOffset = [BitConverter]::ToInt32($bytes, 0x3C)
    if ($peOffset -lt 0 -or $peOffset + 24 -gt $bytes.Length) {
        throw "invalid PE header offset: $File"
    }
    if ($bytes[$peOffset] -ne 0x50 -or $bytes[$peOffset + 1] -ne 0x45 -or
        $bytes[$peOffset + 2] -ne 0 -or $bytes[$peOffset + 3] -ne 0) {
        throw "missing PE signature: $File"
    }
    $coffOffset = $peOffset + 4
    $numberOfSections = [BitConverter]::ToUInt16($bytes, $coffOffset + 2)
    $optionalSize = [BitConverter]::ToUInt16($bytes, $coffOffset + 16)
    $optionalOffset = $coffOffset + 20
    $magic = [BitConverter]::ToUInt16($bytes, $optionalOffset)
    if ($magic -eq 0x10B) {
        $importDirectoryOffset = $optionalOffset + 96 + 8
    }
    elseif ($magic -eq 0x20B) {
        $importDirectoryOffset = $optionalOffset + 112 + 8
    }
    else {
        throw "unknown PE optional header magic: $File"
    }

    $osMajor = [BitConverter]::ToUInt16($bytes, $optionalOffset + 40)
    $osMinor = [BitConverter]::ToUInt16($bytes, $optionalOffset + 42)
    $subsystemMajor = [BitConverter]::ToUInt16($bytes, $optionalOffset + 48)
    $subsystemMinor = [BitConverter]::ToUInt16($bytes, $optionalOffset + 50)
    $importRva = [BitConverter]::ToUInt32($bytes, $importDirectoryOffset)

    $sections = @()
    $sectionOffset = $optionalOffset + $optionalSize
    for ($index = 0; $index -lt $numberOfSections; $index++) {
        $offset = $sectionOffset + $index * 40
        $virtualSize = [BitConverter]::ToUInt32($bytes, $offset + 8)
        $virtualAddress = [BitConverter]::ToUInt32($bytes, $offset + 12)
        $rawSize = [BitConverter]::ToUInt32($bytes, $offset + 16)
        $rawPointer = [BitConverter]::ToUInt32($bytes, $offset + 20)
        $sections += [pscustomobject]@{
            VirtualAddress = $virtualAddress
            Size = [Math]::Max($virtualSize, $rawSize)
            RawPointer = $rawPointer
        }
    }

    $rvaToOffset = {
        param([uint32]$rva)
        foreach ($section in $sections) {
            if ($rva -ge $section.VirtualAddress -and
                $rva -lt ($section.VirtualAddress + $section.Size)) {
                return [int]($rva - $section.VirtualAddress + $section.RawPointer)
            }
        }
        throw ("unmapped RVA 0x{0:X} in {1}" -f $rva, $File)
    }

    $imports = @()
    if ($importRva -ne 0) {
        $descriptor = & $rvaToOffset $importRva
        while ($true) {
            if ($descriptor + 20 -gt $bytes.Length) {
                throw "import directory is truncated: $File"
            }
            $originalFirstThunk = [BitConverter]::ToUInt32($bytes, $descriptor)
            $nameRva = [BitConverter]::ToUInt32($bytes, $descriptor + 12)
            $firstThunk = [BitConverter]::ToUInt32($bytes, $descriptor + 16)
            if ($originalFirstThunk -eq 0 -and $nameRva -eq 0 -and $firstThunk -eq 0) {
                break
            }
            $nameOffset = & $rvaToOffset $nameRva
            $nameEnd = $nameOffset
            while ($nameEnd -lt $bytes.Length -and $bytes[$nameEnd] -ne 0) {
                $nameEnd++
            }
            if ($nameEnd -ge $bytes.Length) {
                throw "unterminated import name: $File"
            }
            $imports += [System.Text.Encoding]::ASCII.GetString($bytes, $nameOffset, $nameEnd - $nameOffset)
            $descriptor += 20
        }
    }

    return [pscustomobject]@{
        Imports = $imports
        OsVersion = [version]::new($osMajor, $osMinor)
        SubsystemVersion = [version]::new($subsystemMajor, $subsystemMinor)
    }
}

$allowed = @{}
foreach ($name in $AllowedImports) {
    $allowed[$name.ToLowerInvariant()] = $true
}

$status = 0
foreach ($file in $Path) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        Write-Host ("missing library: {0}" -f $file)
        $status = 1
        continue
    }
    $resolved = (Resolve-Path -LiteralPath $file).Path
    $info = Get-PeInfo -File $resolved
    $importText = if ($info.Imports.Count -gt 0) { $info.Imports -join ', ' } else { '(none)' }
    Write-Host ("{0}: imports=[{1}] subsystem={2} os={3}" -f $resolved, $importText,
        $info.SubsystemVersion, $info.OsVersion)

    $disallowed = @($info.Imports | Where-Object { -not $allowed.ContainsKey($_.ToLowerInvariant()) })
    if ($disallowed.Count -gt 0) {
        Write-Host ("ERROR: {0} imports disallowed runtime dependencies: {1}" -f
            $resolved, ($disallowed -join ', '))
        $status = 1
    }
    if ($info.SubsystemVersion -lt $MinSubsystemVersion) {
        Write-Host ("ERROR: {0} PE subsystem version {1} is lower than {2}" -f
            $resolved, $info.SubsystemVersion, $MinSubsystemVersion)
        $status = 1
    }
    if ($info.OsVersion -lt $MinSubsystemVersion) {
        Write-Host ("ERROR: {0} PE OS version {1} is lower than {2}" -f
            $resolved, $info.OsVersion, $MinSubsystemVersion)
        $status = 1
    }
}

exit $status
