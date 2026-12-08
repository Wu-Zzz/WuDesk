param(
  [Parameter(Mandatory = $true)]
  [string]$Version,
  [switch]$Mesh
)

& (Join-Path $PSScriptRoot "pkg.ps1") -Version $Version -Arch x64 -Mesh:$Mesh
exit $LASTEXITCODE
