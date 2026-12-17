param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('install', 'remove')]
    [string]$Operation,
    [Parameter(Mandatory = $true)]
    [string]$RegisterTool,
    [Parameter(Mandatory = $true)]
    [string]$ManifestPath,
    [Parameter(Mandatory = $true)]
    [string]$AddInSourcePath,
    [Parameter(Mandatory = $true)]
    [string]$AddInPath,
    [Parameter(Mandatory = $true)]
    [string]$LogPath,
    [switch]$AllUsers
)

$ErrorActionPreference = 'Stop'

function Write-AddInLog {
    param([string]$Message)

    $Timestamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $LogPath -Value "[$Timestamp] $Message" -Encoding UTF8
}

function Invoke-RegisterMceApp {
    param(
        [string[]]$Arguments,
        [string]$Action
    )

    Write-AddInLog "Running RegisterMCEApp.exe $Action with arguments: $($Arguments -join ' ')"
    $NativeOutput = & $RegisterTool @Arguments 2>&1
    $NativeExitCode = $LASTEXITCODE
    $NativeOutputText = $NativeOutput -join [Environment]::NewLine

    foreach ($Line in $NativeOutput) {
        Write-AddInLog "RegisterMCEApp.exe output: $([string]$Line)"
    }
    Write-AddInLog "RegisterMCEApp.exe $Action exit code: $NativeExitCode"

    if ($NativeExitCode -ne 0) {
        if ($Action -eq 'unregister') {
            Write-AddInLog 'WARNING: unregister returned a nonzero exit code. This is tolerated because the add-in may not currently be registered; see the captured output above if removal was expected.'
        }
        elseif ($Action -eq 'register' -and $NativeOutputText -match '(?i)already registered') {
            if ($AllUsers) {
                throw 'The Media Center add-in is already registered, and RegisterMCEApp.exe refused the duplicate all-users registration. Review the captured output and remove the existing registration before retrying.'
            }
            Write-AddInLog 'WARNING: RegisterMCEApp.exe reported that the add-in is already registered. Preserving the existing registration and continuing after updating the DLL; no all-users removal or registration was attempted.'
        }
        else {
            throw "RegisterMCEApp.exe registration failed with exit code $NativeExitCode."
        }
    }
}

try {
    Set-Content -LiteralPath $LogPath -Value '' -Encoding UTF8
    Write-AddInLog "Starting '$Operation' operation. PowerShell version: $($PSVersionTable.PSVersion)."
    Write-AddInLog "Media Center registration tool: $RegisterTool"
    Write-AddInLog "Registration manifest: $ManifestPath"
    Write-AddInLog "Add-in destination: $AddInPath"
    Write-AddInLog "All-users registration: $([bool]$AllUsers)"

    $UnregisterArguments = @('/u')
    if ($AllUsers) {
        $UnregisterArguments += '/allusers'
    }
    $UnregisterArguments += $ManifestPath
    Invoke-RegisterMceApp -Arguments $UnregisterArguments -Action 'unregister'

    if ($Operation -eq 'remove') {
        if (Test-Path -LiteralPath $AddInPath) {
            Remove-Item -LiteralPath $AddInPath -Force -ErrorAction Stop
            Write-AddInLog 'Removed the existing Media Center add-in DLL.'
        }
        else {
            Write-AddInLog 'No existing Media Center add-in DLL was present; removal is already complete.'
        }
    }
    else {
        Copy-Item -LiteralPath $AddInSourcePath -Destination $AddInPath -Force -ErrorAction Stop
        Write-AddInLog 'Copied the Media Center add-in DLL into the ehome folder.'

        $RegisterArguments = @()
        if ($AllUsers) {
            $RegisterArguments += '/allusers'
        }
        $RegisterArguments += $ManifestPath
        Invoke-RegisterMceApp -Arguments $RegisterArguments -Action 'register'
    }

    Write-AddInLog "The '$Operation' operation completed successfully."
    exit 0
}
catch {
    $FailureDetails = ($_ | Format-List * -Force | Out-String)
    try {
        Write-AddInLog "ERROR: $FailureDetails"
    }
    catch {
    }
    [Console]::Error.WriteLine($FailureDetails)
    exit 1
}