param(
  [string]$KeyPath = (Join-Path $HOME 'SmartMatrix-backups/ota.key'),
  [string]$ProvisioningKeyPath = ''
)
$ErrorActionPreference = 'Stop'
if (!(Test-Path -LiteralPath $KeyPath)) {
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $KeyPath) | Out-Null
  $bytes = New-Object byte[] 32
  $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
  try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
  $key = [BitConverter]::ToString($bytes).Replace('-', '').ToLowerInvariant()
  New-Item -ItemType File -Path $KeyPath -Value $key -ErrorAction Stop | Out-Null
}
$key = (Get-Content -Raw -LiteralPath $KeyPath).Trim()
if ($key -cnotmatch '^[a-f0-9]{64}$') { throw 'Ongeldige OTA-sleutel.' }
$sha = [Security.Cryptography.SHA256]::Create()
try { $digest = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes($key))).Replace('-', '').ToLowerInvariant() }
finally { $sha.Dispose() }
if (!$ProvisioningKeyPath) { $ProvisioningKeyPath = Join-Path (Split-Path -Parent $KeyPath) 'provisioning.key' }
if (!(Test-Path -LiteralPath $ProvisioningKeyPath)) {
  $bytes = New-Object byte[] 16
  $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
  try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
  $password = [BitConverter]::ToString($bytes).Replace('-', '').ToLowerInvariant()
  New-Item -ItemType File -Path $ProvisioningKeyPath -Value $password -ErrorAction Stop | Out-Null
}
$password = (Get-Content -Raw -LiteralPath $ProvisioningKeyPath).Trim()
if ($password -cnotmatch '^[a-f0-9]{32}$') { throw 'Ongeldige herstelnetwerksleutel.' }
$header = Join-Path $PSScriptRoot '../firmware/include/ota_local.h'
Set-Content -Encoding ascii -LiteralPath $header -Value @(
  '#pragma once',
  ('#define MATRIX_OTA_DIGEST "' + $digest + '"'),
  ('#define MATRIX_PROVISIONING_PASSWORD "' + $password + '"')
)
Write-Host "Lokale OTA-configuratie klaar. Bewaar de sleutel buiten Git: $KeyPath"
Write-Host "Het WPA2-wachtwoord voor het herstelnetwerk staat privé in: $ProvisioningKeyPath"
