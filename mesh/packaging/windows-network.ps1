param([ValidateSet('Install','Remove','Repair')][string]$Action = 'Install')
$ErrorActionPreference = 'Stop'
$stage = 'service lookup'
$root = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'CrossDeskMesh\Network'
$daemon = Join-Path $root 'tailscaled.exe'
$serviceKey = 'SYSTEM\CurrentControlSet\Services\Tailscale'
$files = @('tailscaled.exe','wintun.dll','Wintun-LICENSE.txt','Tailscale-LICENSE.txt','windows-network.ps1')

function Wait-State($service, [string]$state) {
    $service.WaitForStatus([System.ServiceProcess.ServiceControllerStatus]$state, [TimeSpan]::FromSeconds(30))
    $service.Refresh()
}
function Ensure-Running($service) {
    $service.Refresh()
    if ($service.Status -eq 'StopPending') { Wait-State $service Stopped }
    if ($service.Status -eq 'Stopped') { $service.Start() }
    Wait-State $service Running
}
function Stop-Network($service) {
    $service.Refresh()
    if ($service.Status -eq 'StartPending') { Wait-State $service Running }
    if ($service.Status -notin @('Stopped','StopPending')) { $service.Stop() }
    Wait-State $service Stopped
}
function File-Digest([string]$path) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $stream = [IO.File]::Open($path, 'Open', 'Read', [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
        try { return [BitConverter]::ToString($sha.ComputeHash($stream)) }
        finally { $stream.Dispose() }
    } finally { $sha.Dispose() }
}
function Copy-WithRetry([string]$source, [string]$destination) {
    for ($n = 0; $n -lt 20; $n++) {
        try { [IO.File]::Copy($source, $destination, $true); return }
        catch {
            if ($n -ge 19) { throw }
            Start-Sleep -Milliseconds 500
        }
    }
}

try {
    Add-Type -AssemblyName System.ServiceProcess
    # Avoid a WMI dependency. Never take ownership of another installer's service.
    $key = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($serviceKey)
    $svc = $null
    $external = $false
    if ($key) {
        try { $image = [string]$key.GetValue('ImagePath') } finally { $key.Close() }
        $svc = New-Object System.ServiceProcess.ServiceController 'Tailscale'
        if ($image.Trim().Trim('"') -ine $daemon) {
            # Keep the official service and its profile untouched. Stage the
            # embedded files so removal of that service is recoverable offline.
            $external = $true
            if ($Action -eq 'Repair') { throw 'A different Tailscale service is registered' }
            if (!$image -or $image.IndexOf($daemon, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
                throw 'Unrecognized Tailscale service configuration'
            }
        }
    }
    if ($Action -eq 'Remove') {
        $stage = 'remove bundled service'
        if ($svc -and !$external) {
            Stop-Network $svc
            $svc.Dispose()
            & $daemon uninstall-system-daemon
            if ($LASTEXITCODE -ne 0) { throw "Unregister returned $LASTEXITCODE" }
        }
        foreach ($name in $files) {
            $file = Join-Path $root $name
            if ([IO.File]::Exists($file)) { [IO.File]::Delete($file) }
        }
        exit 0
    }

    if ($Action -eq 'Repair' -and $PSScriptRoot -ine $root) {
        throw 'Repair is only supported from the installed network directory'
    }
    $stage = 'verify network files'
    $changed = @()
    foreach ($name in $files) {
        $src = Join-Path $PSScriptRoot $name
        $dst = Join-Path $root $name
        if (![IO.File]::Exists($src)) { throw "Missing $name" }
        if (![IO.File]::Exists($dst) -or (File-Digest $src) -ne (File-Digest $dst)) {
            $changed += $name
        }
    }
    if ($svc -and !$external -and !$changed.Count) {
        $stage = 'resume unchanged service'
        Ensure-Running $svc
        exit 0
    }
    $stage = 'prepare protected network directory'
    [IO.Directory]::CreateDirectory($root) | Out-Null
    $restart = $svc -and !$external -and ($changed -contains 'tailscaled.exe' -or $changed -contains 'wintun.dll')
    if ($restart) {
        $stage = 'stop previous service'
        Stop-Network $svc
    }
    $backup = Join-Path $root ([guid]::NewGuid().ToString())
    $restore = @()
    try {
        foreach ($name in $changed) {
            $stage = "replace $name"
            $dst = Join-Path $root $name
            if ([IO.File]::Exists($dst)) {
                [IO.Directory]::CreateDirectory($backup) | Out-Null
                [IO.File]::Copy($dst, (Join-Path $backup $name))
                $restore += $name
            }
            Copy-WithRetry (Join-Path $PSScriptRoot $name) $dst
        }
        if ($external) { return }
        if (!$svc) {
            $stage = 'register bundled service'
            & $daemon install-system-daemon
            if ($LASTEXITCODE -ne 0) { throw "Registration returned $LASTEXITCODE" }
            $svc = New-Object System.ServiceProcess.ServiceController 'Tailscale'
        }
        $stage = 'configure bundled service'
        $key = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($serviceKey, $true)
        try {
            $vars = @($key.GetValue('Environment') | Where-Object { $_ -and $_ -notmatch '^TS_BIND_TO_INTERFACE_BY_ROUTE=' })
            $vars += 'TS_BIND_TO_INTERFACE_BY_ROUTE=1'
            $key.SetValue('Environment', [string[]]$vars, [Microsoft.Win32.RegistryValueKind]::MultiString)
        } finally { $key.Close() }
        $stage = 'start bundled service'
        Ensure-Running $svc
    } catch {
        $original = $_
        foreach ($name in $restore) {
            try { Copy-WithRetry (Join-Path $backup $name) (Join-Path $root $name) }
            catch { $stage += ' (rollback incomplete)'; break }
        }
        if ($restart) { try { Ensure-Running $svc } catch { $stage += ' (restart failed)' } }
        throw $original
    } finally {
        if ([IO.Directory]::Exists($backup) -and $stage -notmatch 'rollback incomplete') {
            Remove-Item -LiteralPath $backup -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
} catch {
    $cause = $_.Exception.GetBaseException()
    Write-Output ("{0}: {1} (0x{2:X8})" -f $stage, $cause.Message, $cause.HResult)
    exit 1
}
