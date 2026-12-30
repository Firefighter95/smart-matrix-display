# OTA-updates via WiFi

De eerste firmware-installatie gebeurt via USB. De huidige hardwaretest-image gebruikte oorspronkelijk een single-slot partitionering; voor echte rollback-veilige netwerkupdates moet de controller éénmalig worden gemigreerd naar de dual-slot partitionering (`ota_0` + `ota_1`). Daarna kunnen de normale firmware en het LittleFS-portal via het netwerk worden bijgewerkt. De update gaat via de lokale HTTP-server op de ingestelde hostname, standaard `smartmatrix.local`.

## Eenmalige OTA-migratie

Sluit de ESP32 nog één keer aan via USB (standaard `COM3`) en voer vanuit de repository-root uit:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\migrate-ota-partitions.ps1 -Port COM3
```

Dit flash’t de nieuwe partition table, firmware en portalbestanden. Preferences/NVS blijft op dezelfde offset staan. Na deze stap hoeft USB alleen nog als recoverymethode te worden gebruikt.

## Geteste bestanden uploaden

Gebruik PowerShell 7 op een vertrouwd, afgeschermd LAN. Draai voor de eerste build
`./scripts/configure-ota.ps1`. Dit maakt een willekeurige sleutel in
`$HOME/SmartMatrix-backups/ota.key` en een genegeerde header met de SHA-256-hash.
Bewaar de sleutel privé. Herhaal deze stap na een nieuwe checkout met dezelfde
sleutel. Een build zonder header weigert HTTP-OTA en heeft USB nodig voor herstel.
De losse ArduinoOTA-listener is uitgeschakeld. De beheersleutel beveiligt OTA
en vanaf 1.6.5 ook wijzigingen van API-beveiliging. De gewone API krijgt een
afzonderlijke sleutel. De uploader leest die desgewenst uit
`$HOME/SmartMatrix-backups/api.key`, of het opgegeven `-ApiKeyPath`.
HTTP is onversleuteld. Zie [API-beveiliging en herstelnetwerk](security.md).
Het configuratiescript maakt ook een afzonderlijk WPA2-wachtwoord voor het
herstelnetwerk. Bewaar `provisioning.key` samen met de andere privésleutels.

Bouw en test de normale firmware en het portal. Gebruik nooit het image uit
`hardware-validation` op een geïnstalleerd display. Leg de SHA-256 van de geteste
bestanden vast. De uploader bouwt niets en controleert het apparaat, het image
en de actieve melding voordat hij start. Gebruik voor beide stappen hetzelfde
apparaat-ID en dezelfde verwachte firmwareversie.

```powershell
$target = @{ DeviceAddress = 'smartmatrix.local'; DeviceId = $deviceId; ExpectedVersion = $version }
./scripts/upload-network.ps1 @target -ImageSha256 $testedFirmwareHash
# Controleer de nieuwe versie, tijd, configuratie, klok en een kort testbericht.
./scripts/upload-network.ps1 @target -Filesystem -ImageSha256 $testedFilesystemHash
```

De uploader bewaart de ruwe configuratie vóór en na elke update in een eigen
map onder `$HOME/SmartMatrix-backups`. Het wifi-wachtwoord zit niet in de export.
Bij verschil of een ontbrekende herstart stopt de procedure. De twee app-slots
beschermen de lopende firmware tijdens de upload. Het LittleFS-image heeft
één partitie. Er is geen automatische rollback bij een mislukte boot.
Controleer eerst de status en gebruik zo nodig USB-herstel. Gebruik geen
oude firmware om gewijzigde layouts op te slaan. Vanaf 1.6.4 wordt de
basisconfiguratie bij een geslaagde save naar binaire NVS-opslag gemigreerd.
Eerdere firmware kan die basis niet lezen. Vanaf 1.6.6 worden ook gewijzigde
layouts als NVS-blobs opgeslagen. Gebruik bij herstel firmware 1.6.6 of nieuwer
en de ruwe JSON-back-up zodra deze layoutopslag is gebruikt. De nieuwe firmware
leest de oude configuratie en layoutstrings wel. Een downgrade na de migratie
vereist een geschikte herstelprocedure. Zie [layoutopslag](layout-storage.md).

Een herstart wordt geweigerd tijdens een actieve melding. Als een melding
binnenkomt nadat een herstart is gepland, stelt de firmware die herstart uit
tot de meldingen zijn afgehandeld. Actieve audio-uitvoer en microfooncapture
houden een herstart en het starten van een OTA-upload ook tegen.
Controleer vóór elke upload ook zelf de
actieve melding en wachtrij; de uploader doet dat voordat hij begint.
