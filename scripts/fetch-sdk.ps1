$ErrorActionPreference = 'Stop'
# Reproducible mirror of the EuroScope SDK, not FlightStrips application code.
$revision = '16433eabe17cdd01950cc26f2d78cfb4677764b1'
$root = Join-Path $PSScriptRoot '../sdk'
New-Item -ItemType Directory -Force $root | Out-Null
$files = @(
    @{Name='EuroScopePlugIn.h'; Path='third_party/euroscope/EuroScopePlugIn.h'; Hash='1A08A21A991B77C1CC3019EE11EDA9A57C88FB355F61153B6D3356DFC05906FF'},
    @{Name='EuroScopePlugInDll.lib'; Path='lib/EuroScopePlugInDll.lib'; Hash='99B5B5B03ECF01732D10894E0C6C849A6E6B27DFAFA6ECD470207AB60D5524FB'}
)
foreach ($file in $files) {
    $target = Join-Path $root $file.Name
    Invoke-WebRequest "https://raw.githubusercontent.com/flightstrips/FlightStrips/$revision/euroscope-plugin/$($file.Path)" -OutFile $target
    if ((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash -ne $file.Hash) { throw "SDK hash mismatch: $($file.Name)" }
}
Write-Output "Verified EuroScope SDK in $root"
