param(
    [Parameter(Mandatory=$true)][string]$GameRoot,
    [string]$Output = (Join-Path (Get-Location) "CAF-engine-evidence.zip")
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path -LiteralPath $GameRoot).Path
if (!(Test-Path -LiteralPath (Join-Path $root "left4dead2") -PathType Container)) {
    throw "Expected the Left 4 Dead 2 game root (contains left4dead2)."
}
$dest = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if (Test-Path -LiteralPath $dest) { throw "Output already exists: $dest" }
$stage = Join-Path ([IO.Path]::GetTempPath()) ("CAF-evidence-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $modules = @("bin\shaderapidx9.dll","bin\studiorender.dll","left4dead2\bin\client.dll","bin\materialsystem.dll","bin\engine.dll")
    $manifest = @()
    foreach ($rel in $modules) {
        $source = Join-Path $root $rel
        if (!(Test-Path -LiteralPath $source -PathType Leaf)) {
            $manifest += [ordered]@{ relative_path=$rel; present=$false }
            continue
        }
        $target = Join-Path $stage $rel
        New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force | Out-Null
        Copy-Item -LiteralPath $source -Destination $target
        $manifest += [ordered]@{ relative_path=$rel; present=$true; bytes=(Get-Item -LiteralPath $target).Length; sha256=(Get-FileHash -Algorithm SHA256 -LiteralPath $target).Hash.ToLowerInvariant() }
    }
    ConvertTo-Json -InputObject $manifest -Depth 4 | Set-Content -LiteralPath (Join-Path $stage "manifest.json") -Encoding UTF8
    Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $dest
    Write-Host "Evidence archive: $dest"
    Write-Host "Contains only requested local DLL copies and SHA256 manifest; do not publish."
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
