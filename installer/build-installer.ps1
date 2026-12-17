param(
    [string]$BridgePath = '',
    [string]$AddInPath = '',
    [string]$MediaCenterMsiPath = '',
    [string]$IconPath = '',
    [string]$InnoSetupCompiler = '',
    [string]$RuntimeDirectory = '',
    [string]$OutputPath = ''
)

$ErrorActionPreference = 'Stop'
$projectRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))

if ([string]::IsNullOrWhiteSpace($BridgePath)) {
    $bridgeCandidates = @(
        (Join-Path $projectRoot 'build\wmc2rpc.exe'),
        (Join-Path $projectRoot 'cmake-build-debug\wmc2rpc.exe')
    )
    foreach ($candidate in $bridgeCandidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $BridgePath = $candidate
            break
        }
    }
}
if ([string]::IsNullOrWhiteSpace($BridgePath) -or -not (Test-Path -LiteralPath $BridgePath -PathType Leaf)) {
    throw 'Could not find wmc2rpc.exe. Build the bridge or pass -BridgePath.'
}
$BridgePath = (Resolve-Path -LiteralPath $BridgePath).Path

if ([string]::IsNullOrWhiteSpace($RuntimeDirectory)) {
    $buildCachePath = Join-Path (Split-Path -Parent $BridgePath) 'CMakeCache.txt'
    if (Test-Path -LiteralPath $buildCachePath -PathType Leaf) {
        foreach ($cacheLine in [System.IO.File]::ReadAllLines($buildCachePath)) {
            if ($cacheLine -match '^CMAKE_CXX_COMPILER:FILEPATH=(.+)$') {
                $compilerPath = $Matches[1].Replace('/', '\')
                $compilerRuntimeDirectory = Split-Path -Parent $compilerPath
                if (Test-Path -LiteralPath $compilerRuntimeDirectory -PathType Container) {
                    $RuntimeDirectory = $compilerRuntimeDirectory
                }
                break
            }
        }
    }
}
if (-not [string]::IsNullOrWhiteSpace($RuntimeDirectory)) {
    if (-not (Test-Path -LiteralPath $RuntimeDirectory -PathType Container)) {
        throw ('MinGW runtime directory not found: ' + $RuntimeDirectory)
    }
    $RuntimeDirectory = (Resolve-Path -LiteralPath $RuntimeDirectory).Path
}

if ([string]::IsNullOrWhiteSpace($AddInPath)) {
    $addInCandidates = @(
        (Join-Path $projectRoot 'mediacenter_addin\bin\Release\net35\wmc2rpc.MediaCenterAddIn.dll'),
        (Join-Path $projectRoot 'mediacenter_addin\bin\Release\net48\wmc2rpc.MediaCenterAddIn.dll')
    )
    foreach ($candidate in $addInCandidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $AddInPath = $candidate
            break
        }
    }
}
if (-not [string]::IsNullOrWhiteSpace($AddInPath)) {
    if (-not (Test-Path -LiteralPath $AddInPath -PathType Leaf)) {
        throw ('Add-in DLL not found: ' + $AddInPath)
    }
    $AddInPath = (Resolve-Path -LiteralPath $AddInPath).Path
}
if ([string]::IsNullOrWhiteSpace($AddInPath)) {
    throw 'The Media Center add-in is required. Build it or pass -AddInPath.'
}

if ([string]::IsNullOrWhiteSpace($MediaCenterMsiPath)) {
    $MediaCenterMsiPath = Join-Path $env:USERPROFILE 'Downloads\wmcsetup-x64.msi'
}
if (-not (Test-Path -LiteralPath $MediaCenterMsiPath -PathType Leaf)) {
    throw ('Windows Media Center installer MSI not found: ' + $MediaCenterMsiPath)
}
$MediaCenterMsiPath = (Resolve-Path -LiteralPath $MediaCenterMsiPath).Path

if ([string]::IsNullOrWhiteSpace($IconPath)) {
    $IconPath = Join-Path $env:USERPROFILE 'Downloads\wmc2rpc-icon.ico'
}
if (-not (Test-Path -LiteralPath $IconPath -PathType Leaf)) {
    throw ('wmc2rpc tray icon not found: ' + $IconPath)
}
$IconPath = (Resolve-Path -LiteralPath $IconPath).Path

$registrationPath = Join-Path $projectRoot 'mediacenter_addin\wmc2rpc.MediaCenterAddIn.registration.xml'
if (-not (Test-Path -LiteralPath $registrationPath -PathType Leaf)) {
    throw 'Media Center registration manifest not found.'
}

if ([string]::IsNullOrWhiteSpace($OutputPath)) {
    $OutputPath = Join-Path $projectRoot 'dist\wmc2rpc-setup.exe'
} elseif (-not [System.IO.Path]::IsPathRooted($OutputPath)) {
    $OutputPath = Join-Path $projectRoot $OutputPath
}
$OutputPath = [System.IO.Path]::GetFullPath($OutputPath)
$outputDirectory = Split-Path -Parent $OutputPath
if (-not (Test-Path -LiteralPath $outputDirectory -PathType Container)) {
    New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
}

$buildDirectory = Join-Path $PSScriptRoot 'build'
$payloadDirectory = Join-Path $buildDirectory 'payload'
if (-not (Test-Path -LiteralPath $payloadDirectory -PathType Container)) {
    New-Item -ItemType Directory -Path $payloadDirectory -Force | Out-Null
}

Copy-Item -LiteralPath $BridgePath -Destination (Join-Path $payloadDirectory 'wmc2rpc.exe') -Force
Copy-Item -LiteralPath $IconPath -Destination (Join-Path $payloadDirectory 'wmc2rpc-icon.ico') -Force
Copy-Item -LiteralPath $MediaCenterMsiPath -Destination (Join-Path $payloadDirectory 'wmcsetup-x64.msi') -Force

$packagedAddInPath = Join-Path $payloadDirectory 'wmc2rpc.MediaCenterAddIn.dll'
$packagedRegistrationPath = Join-Path $payloadDirectory 'wmc2rpc.MediaCenterAddIn.registration.xml'
$frameworkPath = Join-Path $payloadDirectory 'mediacenter-addin-framework.txt'
$runtimeManifestPath = Join-Path $payloadDirectory 'runtime-files.txt'
$runtimeNames = @('libstdc++-6.dll', 'libgcc_s_seh-1.dll', 'libwinpthread-1.dll')
$packagedRuntimeNames = @()
if (-not [string]::IsNullOrWhiteSpace($RuntimeDirectory)) {
    foreach ($runtimeName in $runtimeNames) {
        $runtimeSource = Join-Path $RuntimeDirectory $runtimeName
        if (Test-Path -LiteralPath $runtimeSource -PathType Leaf) {
            Copy-Item -LiteralPath $runtimeSource -Destination (Join-Path $payloadDirectory $runtimeName) -Force
            $packagedRuntimeNames += $runtimeName
        }
    }
}
foreach ($runtimeName in $runtimeNames) {
    if ($packagedRuntimeNames -notcontains $runtimeName) {
        $staleRuntime = Join-Path $payloadDirectory $runtimeName
        if (Test-Path -LiteralPath $staleRuntime -PathType Leaf) {
            Remove-Item -LiteralPath $staleRuntime -Force
        }
    }
}
[System.IO.File]::WriteAllLines($runtimeManifestPath, $packagedRuntimeNames, [System.Text.Encoding]::ASCII)

Copy-Item -LiteralPath $AddInPath -Destination $packagedAddInPath -Force
Copy-Item -LiteralPath $registrationPath -Destination $packagedRegistrationPath -Force
$frameworkMatch = [System.Text.RegularExpressions.Regex]::Match($AddInPath, 'net(35|48)', [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
$framework = if ($frameworkMatch.Success) { $frameworkMatch.Groups[1].Value } else { 'unknown' }
[System.IO.File]::WriteAllText($frameworkPath, $framework, [System.Text.Encoding]::ASCII)

$programFiles = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFiles)
$programFilesX86 = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFilesX86)
if ([string]::IsNullOrWhiteSpace($InnoSetupCompiler)) {
    $compilerCandidates = @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        (Join-Path $programFilesX86 'Inno Setup 6\ISCC.exe'),
        (Join-Path $programFiles 'Inno Setup 6\ISCC.exe'),
        (Join-Path $programFiles 'Inno Setup 7\ISCC.exe')
    )
    foreach ($candidate in $compilerCandidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $InnoSetupCompiler = $candidate
            break
        }
    }
}
if ([string]::IsNullOrWhiteSpace($InnoSetupCompiler) -or
    -not (Test-Path -LiteralPath $InnoSetupCompiler -PathType Leaf)) {
    throw 'Inno Setup Compiler (ISCC.exe) was not found. Install Inno Setup or pass -InnoSetupCompiler.'
}
$InnoSetupCompiler = (Resolve-Path -LiteralPath $InnoSetupCompiler).Path

if ([System.IO.Path]::GetExtension($OutputPath) -ne '.exe') {
    throw 'Inno Setup output must use the .exe extension.'
}

$packageBaseName = [System.IO.Path]::GetFileNameWithoutExtension($OutputPath)
$buildingBaseName = $packageBaseName + '.building-' + [Guid]::NewGuid().ToString('N')
$buildingOutputPath = Join-Path $outputDirectory ($buildingBaseName + '.exe')
$innoScriptPath = Join-Path $PSScriptRoot 'wmc2rpc.iss'
if (-not (Test-Path -LiteralPath $innoScriptPath -PathType Leaf)) {
    throw ('Inno Setup script not found: ' + $innoScriptPath)
}

Write-Output ('Creating Inno Setup package: ' + $OutputPath)
& $InnoSetupCompiler '/Qp' ('/O' + $outputDirectory) ('/F' + $buildingBaseName) $innoScriptPath
if ($LASTEXITCODE -ne 0) {
    if (Test-Path -LiteralPath $buildingOutputPath -PathType Leaf) {
        Remove-Item -LiteralPath $buildingOutputPath -Force
    }
    throw ('Inno Setup Compiler failed with exit code ' + $LASTEXITCODE + '.')
}
if (-not (Test-Path -LiteralPath $buildingOutputPath -PathType Leaf)) {
    throw 'Inno Setup Compiler did not create the requested package.'
}
Move-Item -LiteralPath $buildingOutputPath -Destination $OutputPath -Force

$package = Get-Item -LiteralPath $OutputPath
Write-Output ('Created ' + $package.FullName + ' (' + $package.Length + ' bytes) with Inno Setup.')