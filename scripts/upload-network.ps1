param(
  [Alias('Host')][ValidatePattern('^[a-zA-Z0-9.-]+$')][string]$DeviceAddress = 'smartmatrix.local',
  [switch]$Filesystem,
  [string]$KeyPath = (Join-Path $HOME 'SmartMatrix-backups/ota.key'),
  [string]$ApiKeyPath = (Join-Path $HOME 'SmartMatrix-backups/api.key'),
  [Parameter(Mandatory)][string]$DeviceId,
  [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$ImageSha256,
  [Parameter(Mandatory)][string]$ExpectedVersion
)

# Upload the exact previously tested artifact. Never rebuild inside this step.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$kind = if ($Filesystem) { 'filesystem' } else { 'firmware' }
$file = if ($Filesystem) { 'littlefs.bin' } else { 'firmware.bin' }
$image = Join-Path $root "firmware/.pio/build/waveshare-esp32-s3-rgb-matrix/$file"
if ((Get-FileHash -LiteralPath $image).Hash -ne $ImageSha256) { throw 'Het image is gewijzigd.' }
$base = "http://$DeviceAddress/api/v1"
$apiHeaders = @{}
if (Test-Path -LiteralPath $ApiKeyPath) {
  $apiKey = (Get-Content -Raw -LiteralPath $ApiKeyPath).Trim()
  if ($apiKey -cnotmatch '^[a-f0-9]{64}$') { throw 'Ongeldige API-sleutel.' }
  $apiHeaders['X-Smart-Matrix-Token'] = $apiKey
}
$before = Invoke-RestMethod "$base/status" -Headers $apiHeaders -TimeoutSec 6
if (!$before.online -or $before.device_id -ne $DeviceId -or $before.hardware_profile -ne 'WAVESHARE_ESP32_S3_RGB_MATRIX' -or $before.resolution -ne '128x64') { throw 'Onverwacht display.' }
$diag = Invoke-RestMethod "$base/diagnostics" -Headers $apiHeaders -TimeoutSec 6
if ($Filesystem -and (!$diag.otaConfigured -or $before.firmware -ne $ExpectedVersion)) { throw 'Installeer eerst de juiste firmware.' }
$key = (Get-Content -LiteralPath $KeyPath -Raw).Trim()
if ($key -cnotmatch '^[a-f0-9]{64}$') { throw 'Ongeldige sleutel.' }
$sha = [Security.Cryptography.SHA256]::Create()
try { $digest = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes($key))).Replace('-', '').ToLowerInvariant() }
finally { $sha.Dispose() }
if (!(Select-String -Quiet -SimpleMatch -Pattern $digest -Path "$root/firmware/include/ota_local.h")) { throw 'De sleutel hoort niet bij deze buildconfiguratie.' }
$folder = Join-Path $HOME ("SmartMatrix-backups/" + (Get-Date -Format yyyyMMdd-HHmmss) + "-$kind")
New-Item -ItemType Directory -Path $folder | Out-Null
Invoke-WebRequest -UseBasicParsing "$base/config" -Headers $apiHeaders -OutFile "$folder/config.json" -TimeoutSec 10
$cfg = Get-Content -Raw -Encoding UTF8 "$folder/config.json" | ConvertFrom-Json
if (!$cfg.display -or !$cfg.clock -or $null -eq $cfg.layouts) { throw 'Onvolledige back-up.' }
$before | ConvertTo-Json -Depth 20 | Set-Content "$folder/status.json" -Encoding UTF8
Write-Host "Back-up $folder"
$latest = Invoke-RestMethod "$base/status" -Headers $apiHeaders -TimeoutSec 5
if ($latest.device_id -ne $DeviceId -or $latest.mode -notin 'CLOCK','WEATHER','OFF' -or $latest.queue_length -or $latest.active_event) { throw 'Geen upload tijdens een melding of bij een ander apparaat.' }
$size = (Get-Item -LiteralPath $image).Length
$headers = @("X-Matrix-Size: $size")
if ($diag.otaConfigured) { $headers += "X-Smart-Matrix-Token: $key" }
$headers | curl.exe --max-time 300 --fail --silent --show-error --header '@-' --form ("${kind}=@$image") "$base/ota/$kind"
if ($LASTEXITCODE -notin 0,52,56) { throw "Upload mislukt ($LASTEXITCODE)." }

$verified = $false
for ($attempt = 0; $attempt -lt 50; $attempt++) {
  Start-Sleep -Seconds 2
  try { $after = Invoke-RestMethod "$base/status" -Headers $apiHeaders -TimeoutSec 3 } catch { continue }
  if ($after.device_id -ne $DeviceId) { throw 'Apparaat-ID veranderd.' }
  if (!$after.online -or $after.uptime -ge $latest.uptime -or $after.uptime -lt 5 -or $after.firmware -ne $ExpectedVersion -or $after.event_queue_version -ne 1) { continue }
  if ($before.time_synced -and !$after.time_synced) { continue }
  if ($after.display_enabled -ne $before.display_enabled -or $after.active_layout -ne $before.active_layout) { throw 'Displaystatus gewijzigd.' }
  $newDiag = Invoke-RestMethod "$base/diagnostics" -Headers $apiHeaders -TimeoutSec 5
  if (!$newDiag.otaConfigured -or !$newDiag.otaAvailable -or !$newDiag.portalBytes) { throw 'OTA of portal niet beschikbaar.' }
  if (!$Filesystem -and $diag.otaSlot -and $diag.otaSlot -eq $newDiag.otaSlot) { throw 'Geen slotwisseling.' }
  Invoke-WebRequest -UseBasicParsing "$base/config" -Headers $apiHeaders -OutFile "$folder/after.json" -TimeoutSec 10
  $stored = Get-Content -Raw -Encoding UTF8 "$folder/after.json" | ConvertFrom-Json
  if (($cfg | ConvertTo-Json -Depth 80 -Compress) -cne ($stored | ConvertTo-Json -Depth 80 -Compress)) { throw 'Configuratie verschilt na herstart.' }
  $index = Invoke-WebRequest -UseBasicParsing "http://$DeviceAddress/" -TimeoutSec 10
  if ($index.StatusCode -ne 200) { throw 'Webportal onbereikbaar.' }
  if ($Filesystem) {
    foreach ($asset in Get-ChildItem "$root/firmware/data/assets" -File | Where-Object Extension -in '.js','.css') {
      if ($index.Content -notmatch [regex]::Escape($asset.Name)) { throw 'Andere portalversie.' }
      $copy = Join-Path $folder $asset.Name
      & curl.exe -fsS --compressed --max-time 25 -o $copy "http://$DeviceAddress/assets/$($asset.Name)"
      if ($LASTEXITCODE -ne 0 -or (Get-FileHash $copy).Hash -ne (Get-FileHash $asset.FullName).Hash) { throw 'Portaalbestand verschilt.' }
    }
  }
  $after | Select-Object online,firmware,uptime,mode,active_layout,time_synced,heap_free
  $verified = $true
  break
}
if (!$verified) { throw 'Geen bevestigde herstart met verwachte firmware.' }
