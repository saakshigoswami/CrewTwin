param(
    [string]$EnvFile = "config\qnx_target.env"
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path $EnvFile)) {
    Write-Error "Missing $EnvFile. Copy config\qnx_target.env.example to $EnvFile and set QNX_VM_IP."
}

$cfg = @{}
Get-Content $EnvFile | ForEach-Object {
    $line = $_.Trim()
    if ($line -and -not $line.StartsWith("#") -and $line.Contains("=")) {
        $parts = $line.Split("=", 2)
        $cfg[$parts[0].Trim()] = $parts[1].Trim()
    }
}

$vmIp = $cfg["QNX_VM_IP"]
$vmUser = if ($cfg["QNX_USER"]) { $cfg["QNX_USER"] } else { "root" }
$qnxArch = if ($cfg["QNX_ARCH"]) { $cfg["QNX_ARCH"] } else { "x86_64" }
$targetDir = if ($cfg["QNX_TARGET_DIR"]) { $cfg["QNX_TARGET_DIR"] } else { "/tmp/crewtwin" }

$sdpEnv = "$env:USERPROFILE\qnx800\qnxsdp-env.bat"
if (-not (Test-Path $sdpEnv)) {
    $sdpEnv = "C:\qnx800\qnxsdp-env.bat"
}
if (-not (Test-Path $sdpEnv)) {
    Write-Error "Could not locate qnxsdp-env.bat. Set up QNX SDP 8.0.6 environment first."
}

Write-Host "[deploy] Building QNX binaries for $qnxArch..."
cmd /c "call `"$sdpEnv`" && make -C qnx QNX_ARCH=$qnxArch all"
if ($LASTEXITCODE -ne 0) {
    throw "QNX build failed with exit code $LASTEXITCODE"
}

Write-Host "[deploy] Copying binaries and config to ${vmUser}@${vmIp}:${targetDir}..."
ssh "${vmUser}@${vmIp}" "mkdir -p $targetDir/qnx/bin $targetDir/qnx/run $targetDir/config"
scp qnx/bin/* "${vmUser}@${vmIp}:${targetDir}/qnx/bin/"
scp qnx/run/*.sh "${vmUser}@${vmIp}:${targetDir}/qnx/run/"
scp config/crewtwin.conf "${vmUser}@${vmIp}:${targetDir}/config/"
ssh "${vmUser}@${vmIp}" "chmod +x $targetDir/qnx/bin/* $targetDir/qnx/run/*.sh"

Write-Host ""
Write-Host "[deploy] Done! Run on QNX VM:"
Write-Host "  ssh ${vmUser}@${vmIp}"
Write-Host "  cd ${targetDir} && ./qnx/run/start.sh"
Write-Host ""
Write-Host "Then stream from Windows host:"
Write-Host "  py -m bridge.bridge --source synthetic --host ${vmIp} --port 5005"
