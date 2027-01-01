#requires -Version 7.0

[CmdletBinding()]
param(
    [string] $VisualStudioPath
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

function Get-TargetScanState {
    param([datetime] $Since, [string] $Executable)

    $matchingScans = [System.Collections.Generic.HashSet[string]]::new()
    $events = Get-WinEvent -FilterHashtable @{
        LogName = 'Microsoft-Windows-Windows Defender/Operational'
        Id = 1000, 1001, 1002
        StartTime = $Since
    } -Oldest -ErrorAction SilentlyContinue
    foreach ($eventRecord in $events) {
        [xml] $eventXml = $eventRecord.ToXml()
        $fields = @{}
        foreach ($field in $eventXml.Event.EventData.Data) {
            $fields[$field.Name] = $field.InnerText
        }
        $scanId = [string] $fields['Scan ID']
        if (!$scanId) { continue }
        if ($eventRecord.Id -eq 1000) {
            $resources = [string] $fields['Scan Resources']
            if ($resources.IndexOf("file:_$Executable", [StringComparison]::OrdinalIgnoreCase) -ge 0) {
                [void] $matchingScans.Add($scanId)
            }
        }
        elseif ($matchingScans.Contains($scanId)) {
            if ($eventRecord.Id -eq 1001) { return 'Completed' }
            return 'Canceled'
        }
    }
    return 'Unconfirmed'
}

function Get-TargetDetections {
    param([string] $Executable)

    Get-MpThreatDetection | Where-Object {
        ($_.Resources -join [Environment]::NewLine).IndexOf($Executable, [StringComparison]::OrdinalIgnoreCase) -ge 0
    }
}

if (!$VisualStudioPath) {
    $programFilesX86 = [Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    $vsWhere = Join-Path $programFilesX86 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (!(Test-Path -LiteralPath $vsWhere -PathType Leaf)) {
        throw 'Visual Studio Installer was not found. Pass -VisualStudioPath for a VS 2026 installation.'
    }
    $VisualStudioPath = & $vsWhere -latest -products '*' -version '[18.0,19.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($LASTEXITCODE -ne 0 -or !$VisualStudioPath) {
        throw 'Visual Studio 2026 with the x64 C++ tools was not found.'
    }
}

$vsRoot = (Resolve-Path -LiteralPath $VisualStudioPath).Path
$cmake = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
$toolchain = Join-Path $vsRoot 'VC/vcpkg/scripts/buildsystems/vcpkg.cmake'
foreach ($file in @($cmake, $toolchain)) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Required Visual Studio component is missing: $file" }
}

$defenderBefore = Get-MpComputerStatus
if (!$defenderBefore.RealTimeProtectionEnabled) {
    throw 'Defender real-time protection must be on to verify the build.'
}

$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$verificationRoot = Join-Path $projectRoot ('build/clean-verification-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$cmakeBuild = Join-Path $verificationRoot 'msvc'
$installed = Join-Path $verificationRoot 'vcpkg-installed'
$downloads = Join-Path $verificationRoot 'downloads'
$registries = Join-Path $verificationRoot 'registries'
$triplets = Join-Path $projectRoot 'external/bodyslide/.github/vcpkg-triplets'
$configureLog = Join-Path $verificationRoot 'configure.log'
$buildLog = Join-Path $verificationRoot 'build.log'
$scanLog = Join-Path $verificationRoot 'scan.log'
$executable = Join-Path $cmakeBuild 'RelWithDebInfo/bodyslide-XML-tool.exe'

[void] (New-Item -ItemType Directory -Path $verificationRoot)
[void] (New-Item -ItemType Directory -Path $downloads, $registries)
Write-Output "Verification directory: $verificationRoot"

$vcpkgOptions = '--x-buildtrees-root=' + (Join-Path $verificationRoot 'buildtrees') +
    ';--x-packages-root=' + (Join-Path $verificationRoot 'packages')
$configureArgs = @(
    '-S', $projectRoot, '-B', $cmakeBuild, '-G', 'Visual Studio 18 2026', '-A', 'x64',
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain", '-DVCPKG_TARGET_TRIPLET=x64-windows-static-release',
    "-DVCPKG_INSTALLED_DIR=$installed", "-DVCPKG_OVERLAY_TRIPLETS=$triplets",
    "-DVCPKG_INSTALL_OPTIONS=$vcpkgOptions"
)
$buildEnvironment = @{
    VCPKG_DOWNLOADS = $downloads
    VCPKG_BINARY_SOURCES = 'clear'
    X_VCPKG_REGISTRIES_CACHE = $registries
    VCPKG_DISABLE_METRICS = '1'
    VCPKG_MAX_CONCURRENCY = '4'
}

$previousEnvironment = @{}
try {
    foreach ($name in $buildEnvironment.Keys) {
        $previousEnvironment[$name] = [Environment]::GetEnvironmentVariable($name)
        [Environment]::SetEnvironmentVariable($name, $buildEnvironment[$name])
    }

    & $cmake @configureArgs 2>&1 | Tee-Object -FilePath $configureLog
    if ($LASTEXITCODE -ne 0) { throw "Configure failed with exit code $LASTEXITCODE. See $configureLog" }

    & $cmake --build $cmakeBuild --config RelWithDebInfo --parallel 2 2>&1 | Tee-Object -FilePath $buildLog
    $buildExit = $LASTEXITCODE
}
finally {
    foreach ($name in $previousEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($name, $previousEnvironment[$name])
    }
}

"Candidate: $executable" | Tee-Object -FilePath $scanLog
"Defender security intelligence at build start: $($defenderBefore.AntivirusSignatureVersion)" | Tee-Object -FilePath $scanLog -Append
try {
    if ($buildExit -ne 0) { throw "Build failed with exit code $buildExit. See $buildLog" }
    if (!(Test-Path -LiteralPath $executable -PathType Leaf)) { throw 'Build executable is missing.' }

    $scanStarted = (Get-Date).AddSeconds(-1)
    Start-MpScan -ScanType CustomScan -ScanPath $executable
    $deadline = (Get-Date).AddSeconds(15)
    do {
        $scanState = Get-TargetScanState -Since $scanStarted -Executable $executable
        if ($scanState -ne 'Unconfirmed') { break }
        Start-Sleep -Seconds 1
    } while ((Get-Date) -lt $deadline)
    "Defender custom scan: $scanState" | Tee-Object -FilePath $scanLog -Append
    if ($scanState -ne 'Completed') { throw 'A completed Defender scan of this exact file could not be verified.' }

    $defenderAfter = Get-MpComputerStatus
    "Defender security intelligence after scan: $($defenderAfter.AntivirusSignatureVersion)" | Tee-Object -FilePath $scanLog -Append
    if (!$defenderAfter.RealTimeProtectionEnabled) { throw 'Defender real-time protection is off.' }

    $hash = Get-FileHash -LiteralPath $executable -Algorithm SHA256
    if (@(Get-TargetDetections -Executable $executable).Count) {
        throw 'Defender reported a detection for the new executable.'
    }
    "SHA-256: $($hash.Hash)" | Tee-Object -FilePath $scanLog -Append
    'Defender recorded no detection for the new executable.' | Tee-Object -FilePath $scanLog -Append
}
catch {
    $failure = $_
    "Verification failed: $($failure.Exception.Message)" | Tee-Object -FilePath $scanLog -Append
    Get-TargetDetections -Executable $executable |
        Select-Object ThreatID, InitialDetectionTime, ActionSuccess, ThreatStatusID |
        Format-List | Out-String | Tee-Object -FilePath $scanLog -Append
    throw $failure
}
