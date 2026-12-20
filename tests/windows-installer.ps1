# Run only on a clean, disposable Windows CI runner. The Start menu entry
# and uninstall registry key must be empty before a real installation.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') {
    throw 'This integration test requires a fresh GitHub-hosted Windows runner.'
}
$installer = (Resolve-Path 'dist/CGTerm-Signal-Setup.exe').Path
$location = Join-Path $env:LOCALAPPDATA 'Programs/CGTerm Signal'
$registry = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\CGTermSignal'
$shortcut = Join-Path ([Environment]::GetFolderPath('Programs')) 'CGTerm Signal.lnk'
foreach ($path in @($location, $registry, $shortcut)) {
    if (Test-Path -LiteralPath $path) { throw "Preexisting installation at $path" }
}
function Invoke-CheckedProgram([string]$File, [string[]]$Arguments) {
    $process = Start-Process -FilePath $File -ArgumentList $Arguments -PassThru
    if (-not $process.WaitForExit(60000)) {
        Stop-Process -Id $process.Id -Force
        throw "Timed out waiting for $File"
    }
    if ($process.ExitCode -ne 0) { throw "$File exited with code $($process.ExitCode)" }
}

Invoke-CheckedProgram $installer @('/S')
$program = Join-Path $location 'cgterm-signal.exe'
foreach ($path in @($program, $registry, $shortcut)) {
    if (-not (Test-Path -LiteralPath $path)) { throw "Missing $path" }
}
$marker = Join-Path $location 'user-file.txt'
Set-Content -Path $marker -Value 'preserve'
$original = $env:APPDATA
try {
    $env:APPDATA = Join-Path $env:RUNNER_TEMP 'Signal fixture'
    New-Item -ItemType Directory -Path $env:APPDATA | Out-Null
    $env:SDL_VIDEODRIVER = 'dummy'
    $env:SDL_AUDIODRIVER = 'dummy'
    $env:CGTERM_ORBIT_PREVIEW = Join-Path $env:APPDATA 'preview.png'
    Invoke-CheckedProgram $program @('-s')
    $profileFile = Join-Path $env:APPDATA 'CGTerm Signal/cgterm.cfg'
    if ((Get-Item $env:CGTERM_ORBIT_PREVIEW).Length -lt 1000) { throw 'No rendered preview' }
    $before = (Get-FileHash $profileFile).Hash
} finally {
    $env:APPDATA = $original
}
Invoke-CheckedProgram $installer @('/S')
Invoke-CheckedProgram (Join-Path $location 'Uninstall.exe') @('/S')
# NSIS copies its uninstaller into a temporary directory before removing itself.
for ($i = 0; $i -lt 120 -and (Test-Path $registry); $i++) {
    Start-Sleep -Milliseconds 250
}
foreach ($path in @($program, $registry, $shortcut)) {
    if (Test-Path -LiteralPath $path) { throw "Uninstall left $path" }
}
if ((Get-FileHash $profileFile).Hash -ne $before -or (Get-Content $marker) -ne 'preserve') {
    throw 'Reinstallation or removal damaged user data'
}
Write-Output 'Silent setup, launch, reinstall, uninstall and profile preservation passed.'
