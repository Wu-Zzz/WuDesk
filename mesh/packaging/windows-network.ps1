param([ValidateSet('Install','Remove')][string]$Action = 'Install')
$ErrorActionPreference = 'Stop'
# Executables run by the service live in a machine-protected, fixed directory.
$root = Join-Path $env:ProgramW6432 'CrossDeskMesh\Network'
$daemon = Join-Path $root 'tailscaled.exe'
$svc = Get-CimInstance Win32_Service -Filter "Name='Tailscale'"
if ($svc -and $svc.PathName.Trim('"') -ine $daemon) {
    # Another installer owns this service and its node identity.
    if ($Action -eq 'Install' -and $svc.State -ne 'Running') { Start-Service Tailscale }
    exit 0
}
if ($Action -eq 'Remove') {
    if ($svc) {
        Stop-Service Tailscale
        & $daemon uninstall-system-daemon
        if ($LASTEXITCODE -ne 0) { throw 'Could not unregister the network service.' }
    }
    if (Test-Path $root) {
        foreach ($name in @('tailscaled.exe','wintun.dll','Wintun-LICENSE.txt','Tailscale-LICENSE.txt')) {
            $f = Join-Path $root $name
            if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force }
        }
    }
    exit 0
}
$files = @('tailscaled.exe','wintun.dll','Wintun-LICENSE.txt','Tailscale-LICENSE.txt')
foreach ($name in $files) {
    if (!(Test-Path -LiteralPath (Join-Path $PSScriptRoot $name) -PathType Leaf)) { throw "Missing $name" }
}
New-Item -ItemType Directory -Path $root -Force | Out-Null
if ($svc) { Stop-Service Tailscale }
try {
    foreach ($name in $files) { Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $root -Force }
    if (!$svc) {
        & $daemon install-system-daemon
        if ($LASTEXITCODE -ne 0) { throw 'Could not register the network service.' }
    }
    # Use the OS route to each destination on multi-interface machines.
    # This installer only reaches this branch for the service it owns.
    $serviceKey = 'HKLM:\SYSTEM\CurrentControlSet\Services\Tailscale'
    $current = (Get-ItemProperty -Path $serviceKey).Environment
    $vars = @($current | Where-Object { $_ -and $_ -notmatch '^TS_BIND_TO_INTERFACE_BY_ROUTE=' })
    $vars += 'TS_BIND_TO_INTERFACE_BY_ROUTE=1'
    New-ItemProperty -Path $serviceKey -Name Environment -PropertyType MultiString -Value $vars -Force | Out-Null
    Start-Service Tailscale
} catch {
    if ($svc) { Start-Service Tailscale -ErrorAction SilentlyContinue }
    throw
}
