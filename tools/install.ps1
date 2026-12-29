<#
Puts Oxet into Counter-Strike 1.6, or takes it out again. Only client.dll changes, and it is kept as client_orig.dll.
  install.ps1 -Game "C:\Program Files (x86)\Steam\steamapps\common\Half-Life"
  install.ps1 -Game "..." -Remove
-Game is the folder that contains hl.exe.
#>
param(
    [Parameter(Mandatory)][string]$Game,
    [string]$Oxet,
    [switch]$Remove
)
$ErrorActionPreference = 'Stop'
if (-not $Oxet) { $Oxet = Join-Path (Split-Path $PSScriptRoot) 'build\Release\client.dll' }   # here, because Windows PowerShell does not know $PSScriptRoot yet in the list above
function Test-Oxet([string]$File) { [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($File)).Contains('OxetVersion') }

$Game = (Resolve-Path -LiteralPath $Game).ProviderPath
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
    # After Steam repairs the game, client.dll is Valve's again and our backup is the same file.
    $same = (Test-Path -LiteralPath $original) -and (Get-FileHash -LiteralPath $original).Hash -eq (Get-FileHash -LiteralPath $client).Hash
    if ((Test-Path -LiteralPath $original) -and -not $same) { throw 'A client_orig.dll from another mod is already here. Start from a clean copy of the game. Nothing was changed.' }
    Move-Item -LiteralPath $client -Destination $original -Force
}
elseif (-not (Test-Path -LiteralPath $original)) { throw 'Oxet is here but client_orig.dll is missing. Start from a clean copy of the game. Nothing was changed.' }
try { Copy-Item -LiteralPath $Oxet -Destination $client -Force }
catch { if (-not $installed) { Move-Item -LiteralPath $original -Destination $client -Force }; throw }
"Oxet is installed in $Game`nStart the game with -insecure. Joining VAC servers with Oxet installed could get you banned."
