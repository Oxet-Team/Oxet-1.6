<#
Puts Oxet into a separate copy of Counter-Strike 1.6, or takes it out again.
  install.ps1 -Game "D:\Games\CS-Oxet"
  install.ps1 -Game "D:\Games\CS-Oxet" -Remove
-Game is the folder that contains hl.exe.
#>
param(
    [Parameter(Mandatory)][string]$Game,
    [string]$Oxet = (Join-Path (Split-Path $PSScriptRoot) 'build\Release\client.dll'),
    [switch]$Remove
)
$ErrorActionPreference = 'Stop'
function Test-Oxet([string]$File) { [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($File)).Contains('OxetVersion') }

$Game = (Resolve-Path -LiteralPath $Game).ProviderPath
if ($Game -match '[\\/]steamapps([\\/]|$)') {
    throw "This is Steam's own game folder. Changing files there can get you banned by VAC. Copy the whole Half-Life folder somewhere else and use the copy."
}
$folder = Join-Path $Game 'cstrike\cl_dlls'
$client = Join-Path $folder 'client.dll'
$original = Join-Path $folder 'client_orig.dll'
if (-not (Test-Path -LiteralPath $client)) { throw "There is no cstrike\cl_dlls\client.dll in $Game. Choose the folder that contains hl.exe." }
$installed = Test-Oxet $client

if ($Remove) {
    if (-not $installed) { return 'Oxet is not installed here. Nothing was changed.' }
    if (-not (Test-Path -LiteralPath $original)) { throw 'client_orig.dll is missing, so the original cannot be put back. Nothing was changed.' }
    Move-Item -LiteralPath $original -Destination $client -Force
    return 'Oxet is removed. The game has its original file back.'
}

if (-not (Test-Path -LiteralPath $Oxet) -or -not (Test-Oxet $Oxet)) { throw "Oxet has not been built yet: $Oxet" }
if (-not $installed) {
    if (Test-Path -LiteralPath $original) { throw 'A client_orig.dll from another mod is already here. Start from a clean copy of the game. Nothing was changed.' }
    Move-Item -LiteralPath $client -Destination $original
}
elseif (-not (Test-Path -LiteralPath $original)) { throw 'Oxet is here but client_orig.dll is missing. Start from a clean copy of the game. Nothing was changed.' }
try { Copy-Item -LiteralPath $Oxet -Destination $client -Force }
catch { if (-not $installed) { Move-Item -LiteralPath $original -Destination $client -Force }; throw }
"Oxet is installed in $Game"
