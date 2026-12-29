# Downloads Valve's Half-Life SDK from Valve's own GitHub page, at the exact version Oxet is built with.
$ErrorActionPreference = 'Stop'
$commit = 'b1b5cf5892918535619b2937bb927e46cb097ba1'
$folder = Join-Path (Split-Path $PSScriptRoot) 'third_party\halflife'
if (-not (Test-Path (Join-Path $folder '.git'))) {
    git init -q $folder
    git -C $folder remote add origin https://github.com/ValveSoftware/halflife
}
git -C $folder fetch -q --depth 1 origin $commit
if ($LASTEXITCODE) { throw 'The download did not work.' }
git -C $folder checkout -q $commit
if ($LASTEXITCODE) { throw 'The download did not work.' }
"SDK ready in $folder"
