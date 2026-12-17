param(
    [switch]$ValidateOnly
)

$ErrorActionPreference = 'Stop'
$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$bridgeSource = Join-Path $scriptRoot 'wmc2rpc.exe'
$addInSource = Join-Path $scriptRoot 'wmc2rpc.MediaCenterAddIn.dll'
$registrationSource = Join-Path $scriptRoot 'wmc2rpc.MediaCenterAddIn.registration.xml'
$mediaCenterMsiSource = Join-Path $scriptRoot 'wmcsetup-x64.msi'
$iconSource = Join-Path $scriptRoot 'wmc2rpc-icon.ico'
$frameworkSource = Join-Path $scriptRoot 'mediacenter-addin-framework.txt'
$runtimeManifestSource = Join-Path $scriptRoot 'runtime-files.txt'

if (-not (Test-Path -LiteralPath $bridgeSource -PathType Leaf)) {
    throw 'The installer payload is missing wmc2rpc.exe.'
}

$hasAddIn = Test-Path -LiteralPath $addInSource -PathType Leaf
if (-not $hasAddIn -or -not (Test-Path -LiteralPath $registrationSource -PathType Leaf)) {
    throw 'The installer payload is missing the required Media Center add-in or its registration manifest.'
}
if (-not (Test-Path -LiteralPath $mediaCenterMsiSource -PathType Leaf)) {
    throw 'The installer payload is missing wmcsetup-x64.msi.'
}
if (-not (Test-Path -LiteralPath $iconSource -PathType Leaf)) {
    throw 'The installer payload is missing wmc2rpc-icon.ico.'
}
$runtimeFiles = @()
if (Test-Path -LiteralPath $runtimeManifestSource -PathType Leaf) {
    $runtimeFiles = @([System.IO.File]::ReadAllLines($runtimeManifestSource) | Where-Object { -not [string]::IsNullOrEmpty($_.Trim()) })
    foreach ($runtimeFile in $runtimeFiles) {
        if ([System.IO.Path]::GetFileName($runtimeFile) -ne $runtimeFile -or
            [System.IO.Path]::GetExtension($runtimeFile) -ne '.dll' -or
            -not (Test-Path -LiteralPath (Join-Path $scriptRoot $runtimeFile) -PathType Leaf)) {
            throw ('The installer payload has an invalid or missing runtime file: ' + $runtimeFile)
        }
    }
}

if ($ValidateOnly) {
    if (-not (Test-Path -LiteralPath $frameworkSource -PathType Leaf)) {
        throw 'The installer payload is missing the add-in framework information.'
    }
    Write-Output 'Installer payload validation passed.'
    exit 0
}

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

function Find-MediaCenterFolder {
    $programFilesX86 = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFilesX86)
    $candidates = @(
        (Join-Path $env:WINDIR 'ehome'),
        (Join-Path $programFilesX86 'ehome')
    )
    foreach ($candidate in $candidates) {
        if ((Test-Path -LiteralPath (Join-Path $candidate 'ehshell.exe') -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $candidate 'RegisterMCEApp.exe') -PathType Leaf)) {
            return $candidate
        }
    }
    return ''
}

$addinFramework = [System.IO.File]::ReadAllText($frameworkSource).Trim()
$detectedMediaCenterFolder = Find-MediaCenterFolder
$mediaCenterMissing = [string]::IsNullOrWhiteSpace($detectedMediaCenterFolder)

$form = New-Object System.Windows.Forms.Form
$form.Text = 'wmc2rpc Setup'
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedDialog'
$form.MaximizeBox = $false
$form.MinimizeBox = $false
$form.ClientSize = New-Object System.Drawing.Size(620, 455)

$titleLabel = New-Object System.Windows.Forms.Label
$titleLabel.Location = New-Object System.Drawing.Point(24, 18)
$titleLabel.Size = New-Object System.Drawing.Size(570, 32)
$titleLabel.Font = New-Object System.Drawing.Font('Segoe UI', 16, [System.Drawing.FontStyle]::Bold)
$titleLabel.Text = 'Install wmc2rpc'
$form.Controls.Add($titleLabel)

$subtitleLabel = New-Object System.Windows.Forms.Label
$subtitleLabel.Location = New-Object System.Drawing.Point(26, 55)
$subtitleLabel.Size = New-Object System.Drawing.Size(570, 25)
$subtitleLabel.Font = New-Object System.Drawing.Font('Segoe UI', 9)
$subtitleLabel.Text = 'Windows Media Center Discord Rich Presence bridge'
$form.Controls.Add($subtitleLabel)

$pageOne = New-Object System.Windows.Forms.Panel
$pageOne.Location = New-Object System.Drawing.Point(24, 92)
$pageOne.Size = New-Object System.Drawing.Size(572, 300)
$form.Controls.Add($pageOne)

$optionTabs = New-Object System.Windows.Forms.TabControl
$optionTabs.Location = New-Object System.Drawing.Point(0, 0)
$optionTabs.Size = New-Object System.Drawing.Size(572, 300)
$pageOne.Controls.Add($optionTabs)

$installTab = New-Object System.Windows.Forms.TabPage
$installTab.Text = 'Install location'
$optionTabs.TabPages.Add($installTab)

$optionsTab = New-Object System.Windows.Forms.TabPage
$optionsTab.Text = 'Options'
$optionTabs.TabPages.Add($optionsTab)

$welcomeLabel = New-Object System.Windows.Forms.Label
$welcomeLabel.Location = New-Object System.Drawing.Point(8, 8)
$welcomeLabel.Size = New-Object System.Drawing.Size(530, 48)
$welcomeLabel.Text = 'This installs the bridge for your Windows account. The Discord desktop client must be running when you use it.'
$installTab.Controls.Add($welcomeLabel)

$installPathLabel = New-Object System.Windows.Forms.Label
$installPathLabel.Location = New-Object System.Drawing.Point(8, 68)
$installPathLabel.Size = New-Object System.Drawing.Size(530, 20)
$installPathLabel.Text = 'Install folder:'
$installTab.Controls.Add($installPathLabel)

$installPathBox = New-Object System.Windows.Forms.TextBox
$installPathBox.Location = New-Object System.Drawing.Point(8, 92)
$installPathBox.Size = New-Object System.Drawing.Size(445, 24)
$installPathBox.Text = Join-Path $env:LOCALAPPDATA 'Programs\wmc2rpc'
$installTab.Controls.Add($installPathBox)

$browseInstallButton = New-Object System.Windows.Forms.Button
$browseInstallButton.Location = New-Object System.Drawing.Point(455, 90)
$browseInstallButton.Size = New-Object System.Drawing.Size(100, 27)
$browseInstallButton.Text = 'Browse...'
$installTab.Controls.Add($browseInstallButton)

$installFolderDialog = New-Object System.Windows.Forms.FolderBrowserDialog
$installFolderDialog.Description = 'Choose where to install wmc2rpc.'
$installFolderDialog.ShowNewFolderButton = $true
$browseInstallButton.Add_Click({
    if (Test-Path -LiteralPath $installPathBox.Text -PathType Container) {
        $installFolderDialog.SelectedPath = $installPathBox.Text
    }
    if ($installFolderDialog.ShowDialog($form) -eq [System.Windows.Forms.DialogResult]::OK) {
        $installPathBox.Text = $installFolderDialog.SelectedPath
    }
})

$addInCheck = New-Object System.Windows.Forms.CheckBox
$bridgeCheck = New-Object System.Windows.Forms.CheckBox
$bridgeCheck.Location = New-Object System.Drawing.Point(8, 8)
$bridgeCheck.Size = New-Object System.Drawing.Size(530, 26)
$bridgeCheck.Text = 'wmc2rpc (Required)'
$bridgeCheck.Checked = $true
$bridgeCheck.Enabled = $false
$optionsTab.Controls.Add($bridgeCheck)

$addInCheck.Location = New-Object System.Drawing.Point(8, 34)
$addInCheck.Size = New-Object System.Drawing.Size(530, 28)
$addInCheck.Text = 'wmc2rpc Media Center add-in (Required)'
$addInCheck.Checked = $true
$addInCheck.Enabled = $false
$optionsTab.Controls.Add($addInCheck)

$mediaCenterPathLabel = New-Object System.Windows.Forms.Label
$mediaCenterPathLabel.Location = New-Object System.Drawing.Point(8, 64)
$mediaCenterPathLabel.Size = New-Object System.Drawing.Size(530, 20)
$mediaCenterPathLabel.Text = 'Media Center folder:'
$optionsTab.Controls.Add($mediaCenterPathLabel)

$mediaCenterPathBox = New-Object System.Windows.Forms.TextBox
$mediaCenterPathBox.Location = New-Object System.Drawing.Point(8, 86)
$mediaCenterPathBox.Size = New-Object System.Drawing.Size(445, 24)
$mediaCenterPathBox.Text = if ($mediaCenterMissing) { Join-Path $env:WINDIR 'ehome' } else { $detectedMediaCenterFolder }
$optionsTab.Controls.Add($mediaCenterPathBox)

$browseMediaCenterButton = New-Object System.Windows.Forms.Button
$browseMediaCenterButton.Location = New-Object System.Drawing.Point(455, 84)
$browseMediaCenterButton.Size = New-Object System.Drawing.Size(100, 27)
$browseMediaCenterButton.Text = 'Browse...'
$optionsTab.Controls.Add($browseMediaCenterButton)

$mediaCenterFolderDialog = New-Object System.Windows.Forms.FolderBrowserDialog
$mediaCenterFolderDialog.Description = 'Choose the Windows Media Center ehome folder.'
$mediaCenterFolderDialog.ShowNewFolderButton = $false
$browseMediaCenterButton.Add_Click({
    if (Test-Path -LiteralPath $mediaCenterPathBox.Text -PathType Container) {
        $mediaCenterFolderDialog.SelectedPath = $mediaCenterPathBox.Text
    }
    if ($mediaCenterFolderDialog.ShowDialog($form) -eq [System.Windows.Forms.DialogResult]::OK) {
        $mediaCenterPathBox.Text = $mediaCenterFolderDialog.SelectedPath
    }
})

$frameworkLabel = New-Object System.Windows.Forms.Label
$frameworkLabel.Location = New-Object System.Drawing.Point(8, 245)
$frameworkLabel.Size = New-Object System.Drawing.Size(530, 35)
$frameworkLabel.Text = 'Bundled add-in target: .NET ' + $addinFramework + '. Windows 7 packages should use a net35 add-in build.'
$optionsTab.Controls.Add($frameworkLabel)

$installMediaCenterCheck = New-Object System.Windows.Forms.CheckBox
$installMediaCenterCheck.Location = New-Object System.Drawing.Point(8, 119)
$installMediaCenterCheck.Size = New-Object System.Drawing.Size(530, 35)
$installMediaCenterCheck.Text = 'Install Windows Media Center (required if not detected)'
$installMediaCenterCheck.Checked = $mediaCenterMissing
$installMediaCenterCheck.Enabled = $mediaCenterMissing
$optionsTab.Controls.Add($installMediaCenterCheck)

$mediaCenterDetectionLabel = New-Object System.Windows.Forms.Label
$mediaCenterDetectionLabel.Location = New-Object System.Drawing.Point(30, 153)
$mediaCenterDetectionLabel.Size = New-Object System.Drawing.Size(510, 34)
$mediaCenterDetectionLabel.Text = if ($mediaCenterMissing) {
    'No ehome installation was found in C:\Windows or C:\Program Files (x86); the bundled MSI will be used.'
} else {
    'Detected Media Center at: ' + $detectedMediaCenterFolder
}
$optionsTab.Controls.Add($mediaCenterDetectionLabel)

$allUsersCheck = New-Object System.Windows.Forms.CheckBox
$allUsersCheck.Location = New-Object System.Drawing.Point(8, 198)
$allUsersCheck.Size = New-Object System.Drawing.Size(530, 42)
$allUsersCheck.Text = 'Install for all users (requires administrator rights)'
$optionsTab.Controls.Add($allUsersCheck)

$allUsersCheck.Add_CheckedChanged({
    if ($allUsersCheck.Checked) {
        $installPathBox.Text = Join-Path ([Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFiles)) 'wmc2rpc'
    } else {
        $installPathBox.Text = Join-Path $env:LOCALAPPDATA 'Programs\wmc2rpc'
    }
})

$pageTwo = New-Object System.Windows.Forms.Panel
$pageTwo.Location = New-Object System.Drawing.Point(24, 92)
$pageTwo.Size = New-Object System.Drawing.Size(572, 300)
$pageTwo.Visible = $false
$form.Controls.Add($pageTwo)

$reviewLabel = New-Object System.Windows.Forms.Label
$reviewLabel.Location = New-Object System.Drawing.Point(0, 0)
$reviewLabel.Size = New-Object System.Drawing.Size(555, 95)
$pageTwo.Controls.Add($reviewLabel)

$adminConsentCheck = New-Object System.Windows.Forms.CheckBox
$adminConsentCheck.Location = New-Object System.Drawing.Point(0, 120)
$adminConsentCheck.Size = New-Object System.Drawing.Size(555, 65)
$adminConsentCheck.Text = 'I understand that registering this add-in for all users requires administrator approval and can change machine-wide Media Center registration (including HKLM).'
$adminConsentCheck.Visible = $false
$pageTwo.Controls.Add($adminConsentCheck)

$progressLabel = New-Object System.Windows.Forms.Label
$progressLabel.Location = New-Object System.Drawing.Point(0, 215)
$progressLabel.Size = New-Object System.Drawing.Size(555, 45)
$progressLabel.Visible = $false
$pageTwo.Controls.Add($progressLabel)

$pageThree = New-Object System.Windows.Forms.Panel
$pageThree.Location = New-Object System.Drawing.Point(24, 92)
$pageThree.Size = New-Object System.Drawing.Size(572, 300)
$pageThree.Visible = $false
$form.Controls.Add($pageThree)

$completeLabel = New-Object System.Windows.Forms.Label
$completeLabel.Location = New-Object System.Drawing.Point(0, 0)
$completeLabel.Size = New-Object System.Drawing.Size(555, 100)
$pageThree.Controls.Add($completeLabel)

$launchCheck = New-Object System.Windows.Forms.CheckBox
$launchCheck.Location = New-Object System.Drawing.Point(0, 120)
$launchCheck.Size = New-Object System.Drawing.Size(555, 30)
$launchCheck.Text = 'Start wmc2rpc when I finish'
$launchCheck.Checked = $true
$pageThree.Controls.Add($launchCheck)

$backButton = New-Object System.Windows.Forms.Button
$backButton.Location = New-Object System.Drawing.Point(350, 410)
$backButton.Size = New-Object System.Drawing.Size(75, 28)
$backButton.Text = '< Back'
$form.Controls.Add($backButton)

$cancelButton = New-Object System.Windows.Forms.Button
$cancelButton.Location = New-Object System.Drawing.Point(430, 410)
$cancelButton.Size = New-Object System.Drawing.Size(75, 28)
$cancelButton.Text = 'Cancel'
$form.Controls.Add($cancelButton)

$nextButton = New-Object System.Windows.Forms.Button
$nextButton.Location = New-Object System.Drawing.Point(510, 410)
$nextButton.Size = New-Object System.Drawing.Size(85, 28)
$nextButton.Text = 'Next >'
$nextButton.Font = New-Object System.Drawing.Font('Segoe UI', 9, [System.Drawing.FontStyle]::Bold)
$form.Controls.Add($nextButton)
$form.AcceptButton = $nextButton
$form.CancelButton = $cancelButton

$script:currentPage = 1
$script:installedBridgePath = ''

function Show-WizardPage([int]$number) {
    $script:currentPage = $number
    $pageOne.Visible = ($number -eq 1)
    $pageTwo.Visible = ($number -eq 2)
    $pageThree.Visible = ($number -eq 3)
    $backButton.Enabled = ($number -gt 1 -and $number -lt 3)
    $nextButton.Enabled = $true
    if ($number -eq 2) {
        $nextButton.Text = 'Install'
    } elseif ($number -eq 3) {
        $nextButton.Text = 'Finish'
    } else {
        $nextButton.Text = 'Next >'
    }
}

function Get-QuotedPowerShellString([string]$value) {
    return "'" + $value.Replace("'", "''") + "'"
}

function Install-MediaCenterAddIn([string]$mediaCenterFolder, [bool]$allUsers) {
    $registerTool = Join-Path $mediaCenterFolder 'RegisterMCEApp.exe'
    $installedAddIn = Join-Path $mediaCenterFolder 'wmc2rpc.MediaCenterAddIn.dll'
    $registrationCommand = if ($allUsers) {
        '& ' + (Get-QuotedPowerShellString $registerTool) + ' /allusers ' + (Get-QuotedPowerShellString $registrationSource)
    } else {
        '& ' + (Get-QuotedPowerShellString $registerTool) + ' ' + (Get-QuotedPowerShellString $registrationSource)
    }
    $elevatedScript = '$ErrorActionPreference = ''Stop''; Copy-Item -LiteralPath ' +
        (Get-QuotedPowerShellString $addInSource) + ' -Destination ' +
        (Get-QuotedPowerShellString $installedAddIn) + ' -Force; ' +
        $registrationCommand + '; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }; exit 0'
    $encodedScript = [Convert]::ToBase64String([System.Text.Encoding]::Unicode.GetBytes($elevatedScript))
    $arguments = '-NoProfile -ExecutionPolicy Bypass -EncodedCommand ' + $encodedScript
    $process = Start-Process -FilePath 'powershell.exe' -ArgumentList $arguments -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -ne 0) {
        throw ('Media Center add-in registration failed with exit code ' + $process.ExitCode + '.')
    }
}

function Install-MediaCenterPackage {
    $arguments = '/i "' + $mediaCenterMsiSource + '" /passive /norestart'
    $process = Start-Process -FilePath 'msiexec.exe' -ArgumentList $arguments -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -notin @(0, 3010)) {
        throw ('Windows Media Center installation failed with exit code ' + $process.ExitCode + '.')
    }
}

function Install-BridgeForAllUsers([string]$installPath) {
    $sharedStartMenu = [Environment]::GetFolderPath([Environment+SpecialFolder]::CommonStartMenu)
    $startMenu = Join-Path $sharedStartMenu 'Programs'
    $elevatedScript = '$ErrorActionPreference = ''Stop''; New-Item -ItemType Directory -Path ' +
        (Get-QuotedPowerShellString $installPath) + ' -Force | Out-Null; Copy-Item -LiteralPath ' +
        (Get-QuotedPowerShellString $bridgeSource) + ' -Destination ' +
        (Get-QuotedPowerShellString (Join-Path $installPath 'wmc2rpc.exe')) + ' -Force; Copy-Item -LiteralPath ' +
        (Get-QuotedPowerShellString $iconSource) + ' -Destination ' +
        (Get-QuotedPowerShellString (Join-Path $installPath 'wmc2rpc-icon.ico')) + ' -Force; '
    foreach ($runtimeFile in $runtimeFiles) {
        $elevatedScript += 'Copy-Item -LiteralPath ' +
            (Get-QuotedPowerShellString (Join-Path $scriptRoot $runtimeFile)) + ' -Destination ' +
            (Get-QuotedPowerShellString (Join-Path $installPath $runtimeFile)) + ' -Force; '
    }
    $elevatedScript += 'New-Item -ItemType Directory -Path ' + (Get-QuotedPowerShellString $startMenu) +
        ' -Force | Out-Null; $shell = New-Object -ComObject WScript.Shell; $shortcut = $shell.CreateShortcut(' +
        (Get-QuotedPowerShellString (Join-Path $startMenu 'wmc2rpc.lnk')) + '); $shortcut.TargetPath = ' +
        (Get-QuotedPowerShellString (Join-Path $installPath 'wmc2rpc.exe')) + '; $shortcut.WorkingDirectory = ' +
        (Get-QuotedPowerShellString $installPath) + '; $shortcut.Description = ''Windows Media Center Discord Rich Presence bridge''; $shortcut.Save(); exit 0'
    $encodedScript = [Convert]::ToBase64String([System.Text.Encoding]::Unicode.GetBytes($elevatedScript))
    $arguments = '-NoProfile -ExecutionPolicy Bypass -EncodedCommand ' + $encodedScript
    $process = Start-Process -FilePath 'powershell.exe' -ArgumentList $arguments -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -ne 0) {
        throw ('All-users bridge installation failed with exit code ' + $process.ExitCode + '.')
    }
}

$backButton.Add_Click({
    if ($script:currentPage -eq 2) {
        Show-WizardPage 1
    }
})

$cancelButton.Add_Click({
    $form.Close()
})

$nextButton.Add_Click({
    if ($script:currentPage -eq 1) {
        if ([string]::IsNullOrEmpty($installPathBox.Text.Trim())) {
            [System.Windows.Forms.MessageBox]::Show('Choose an install folder.', 'wmc2rpc Setup', 'OK', 'Warning') | Out-Null
            return
        }
        if ($mediaCenterMissing -and -not $installMediaCenterCheck.Checked) {
            [System.Windows.Forms.MessageBox]::Show('Windows Media Center was not detected, so its bundled installer must run.', 'wmc2rpc Setup', 'OK', 'Warning') | Out-Null
            return
        }
        if (-not $mediaCenterMissing -and -not (Test-Path -LiteralPath (Join-Path $mediaCenterPathBox.Text 'RegisterMCEApp.exe') -PathType Leaf)) {
            [System.Windows.Forms.MessageBox]::Show('The selected Media Center folder does not contain RegisterMCEApp.exe.', 'wmc2rpc Setup', 'OK', 'Warning') | Out-Null
            return
        }
        if ($allUsersCheck.Checked) {
            $reviewLabel.Text = 'The bridge will be installed for all users in:' + [Environment]::NewLine +
                $installPathBox.Text + [Environment]::NewLine + [Environment]::NewLine
        } else {
            $reviewLabel.Text = 'The bridge will be installed for this Windows account in:' + [Environment]::NewLine +
                $installPathBox.Text + [Environment]::NewLine + [Environment]::NewLine
        }
        if ($installMediaCenterCheck.Checked) {
            $reviewLabel.Text += 'The bundled Windows Media Center MSI will run with administrator approval before the add-in is installed.' + [Environment]::NewLine + [Environment]::NewLine
        }
        if ($addInCheck.Checked) {
            $registerTool = Join-Path $mediaCenterPathBox.Text 'RegisterMCEApp.exe'
            if (-not $mediaCenterMissing -and -not (Test-Path -LiteralPath $registerTool -PathType Leaf)) {
                [System.Windows.Forms.MessageBox]::Show('The selected Media Center folder does not contain RegisterMCEApp.exe.', 'wmc2rpc Setup', 'OK', 'Warning') | Out-Null
                return
            }
            if ($allUsersCheck.Checked) {
                $reviewLabel.Text += 'The .NET ' + $addinFramework + ' add-in will be registered for all users; this may change machine-wide registration (including HKLM).'
            } else {
                $reviewLabel.Text += 'The .NET ' + $addinFramework + ' add-in will be registered for the current user; Windows will request elevation to copy it into the Media Center folder.'
            }
        }
        $adminConsentCheck.Visible = $allUsersCheck.Checked
        $adminConsentCheck.Checked = $false
        $progressLabel.Visible = $false
        Show-WizardPage 2
        return
    }

    if ($script:currentPage -eq 2) {
        if ($allUsersCheck.Checked -and -not $adminConsentCheck.Checked) {
            [System.Windows.Forms.MessageBox]::Show('Confirm the all-users installation and machine-wide registration notice, or go back and turn off the all-users option.', 'wmc2rpc Setup', 'OK', 'Warning') | Out-Null
            return
        }

        $nextButton.Enabled = $false
        $backButton.Enabled = $false
        $progressLabel.Visible = $true
        $progressLabel.Text = 'Installing the selected components...'
        $form.Refresh()

        try {
            if ($installMediaCenterCheck.Checked) {
                $progressLabel.Text = 'Requesting administrator approval to install Windows Media Center...'
                $form.Refresh()
                Install-MediaCenterPackage
            }

            $mediaCenterFolder = Find-MediaCenterFolder
            if ([string]::IsNullOrWhiteSpace($mediaCenterFolder)) {
                throw 'Windows Media Center was not found after the scan or MSI installation.'
            }
            $mediaCenterPathBox.Text = $mediaCenterFolder
            $registerTool = Join-Path $mediaCenterFolder 'RegisterMCEApp.exe'
            if (-not (Test-Path -LiteralPath $registerTool -PathType Leaf)) {
                throw 'The detected Media Center folder does not contain RegisterMCEApp.exe.'
            }

            $installPath = [System.IO.Path]::GetFullPath($installPathBox.Text)
            $script:installedBridgePath = Join-Path $installPath 'wmc2rpc.exe'
            if ($allUsersCheck.Checked) {
                $progressLabel.Text = 'Requesting administrator approval for the all-users installation...'
                $form.Refresh()
                Install-BridgeForAllUsers $installPath
            } else {
                if (-not (Test-Path -LiteralPath $installPath -PathType Container)) {
                    New-Item -ItemType Directory -Path $installPath -Force | Out-Null
                }
                Copy-Item -LiteralPath $bridgeSource -Destination $script:installedBridgePath -Force
                Copy-Item -LiteralPath $iconSource -Destination (Join-Path $installPath 'wmc2rpc-icon.ico') -Force
                foreach ($runtimeFile in $runtimeFiles) {
                    Copy-Item -LiteralPath (Join-Path $scriptRoot $runtimeFile) -Destination (Join-Path $installPath $runtimeFile) -Force
                }

                $startMenu = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'
                if (-not (Test-Path -LiteralPath $startMenu -PathType Container)) {
                    New-Item -ItemType Directory -Path $startMenu -Force | Out-Null
                }
                $shell = New-Object -ComObject WScript.Shell
                $shortcut = $shell.CreateShortcut((Join-Path $startMenu 'wmc2rpc.lnk'))
                $shortcut.TargetPath = $script:installedBridgePath
                $shortcut.WorkingDirectory = $installPath
                $shortcut.Description = 'Windows Media Center Discord Rich Presence bridge'
                $shortcut.Save()
            }

            $progressLabel.Text = 'Requesting administrator approval to install the Media Center add-in...'
            $form.Refresh()
            Install-MediaCenterAddIn $mediaCenterFolder $allUsersCheck.Checked

            $completeLabel.Text = 'Installation is complete.' + [Environment]::NewLine + [Environment]::NewLine +
                'The bridge is installed at:' + [Environment]::NewLine + $script:installedBridgePath + [Environment]::NewLine + [Environment]::NewLine +
                'Keep the Discord desktop client running. wmc2rpc will stay in the notification area; use its icon to open Media Center or close the bridge.'
            Show-WizardPage 3
        } catch {
            $nextButton.Enabled = $true
            $backButton.Enabled = $true
            [System.Windows.Forms.MessageBox]::Show($_.Exception.Message, 'Installation failed', [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Error) | Out-Null
        }
    } elseif ($script:currentPage -eq 3) {
        if ($launchCheck.Checked) {
            Start-Process -FilePath $script:installedBridgePath -WorkingDirectory (Split-Path -Parent $script:installedBridgePath)
        }
        $form.Close()
    }
})

Show-WizardPage 1
$form.ShowDialog() | Out-Null