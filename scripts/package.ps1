# Collects the release files in build/release: the loader, the core, a ZIP for
# offline installs and the manifest the loader checks an update against.
param([string]$BuildDirectory = '')
$ErrorActionPreference = 'Stop'
$root = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$version = (Get-Content (Join-Path $root 'version.txt') -TotalCount 1).Trim()
if ($version -notmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') { throw 'Invalid version' }
if (!$BuildDirectory) { $BuildDirectory = Join-Path $root 'build' }
$binaries = Join-Path $BuildDirectory 'Release'
$release = Join-Path $BuildDirectory 'release-files'
$package = Join-Path $BuildDirectory "package-$version"
foreach ($folder in @($release, $package)) { if (Test-Path $folder) { Remove-Item $folder -Recurse -Force } }
New-Item -ItemType Directory -Force $release, (Join-Path $package "versions/$version") | Out-Null
Copy-Item "$binaries/EKDKReference.dll", "$binaries/EKDKReferenceCore.dll" $release
Copy-Item "$binaries/EKDKReference.dll", "$root/THIRD-PARTY-NOTICES.md" $package
Copy-Item "$binaries/EKDKReferenceCore.dll" "$package/versions/$version"
Compress-Archive -Path "$package/*" -DestinationPath "$release/EKDKControllerPack-$version-win32.zip" -Force
$manifest = [ordered]@{
    version = $version
    architecture = 'x86'
    sha256 = (Get-FileHash "$binaries/EKDKReferenceCore.dll" -Algorithm SHA256).Hash.ToLowerInvariant()
} | ConvertTo-Json
[System.IO.File]::WriteAllText("$release/manifest.json", $manifest)
Get-ChildItem $release | ForEach-Object { Write-Output $_.FullName }
