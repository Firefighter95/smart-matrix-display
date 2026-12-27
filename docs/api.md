# REST API v1

Base path: `/api/v1/`. JSON-velden blijven backward compatible; nieuwe velden zijn optioneel/defaultable.

## Status

`GET /api/v1/status` → `200 OK`

```json
{
  "online": true,
  "device_id": "AABBCCDDEEFF",
  "mode": "CLOCK",
  "brightness": 25,
  "wifi_rssi": -52,
  "uptime": 123456,
  "time_synced": true,
  "firmware": "1.4.0-dev",
  "resolution": "128x64",
  "hardware_profile": "WAVESHARE_ESP32_S3_RGB_MATRIX",
  "panel_profile": "P2_5_128X64_1_32",
  "scan_rows": 32,
  "pin_mapping": "VALIDATED_WITH_MUEN_MZ_I_P2_5_128X64_PANEL",
  "ip": "192.168.1.82",
  "hostname": "smartmatrix",
  "heap_free": 182640,
  "psram_free": 3920000,
  "display_enabled": true
}
```

## Configuratie

`GET /api/v1/config` → volledige displayconfig. `PUT /api/v1/config` accepteert een JSON-object, valideert de body en normaliseert `schemaVersion` naar `3`. WiFi-credentials worden apart in NVS opgeslagen en niet via deze config-export teruggegeven.

## WiFi en provisioning

`GET /api/v1/wifi` geeft netwerkstatus, AP-status, AP-SSID, IP en hostname terug; het wachtwoord wordt nooit teruggegeven.

`PUT /api/v1/wifi` slaat credentials op en start een achtergrondreconnect:

```json
{"ssid":"MijnWifi","password":"voorbeeld-wachtwoord","hostname":"smartmatrix"}
```

Bij ontbrekende credentials start de ESP32 een fallback access point met een SSID zoals `SmartMatrix-99E4`. Als het opgeslagen thuisnetwerk tijdelijk niet bereikbaar is, wordt dit AP na de reconnect-wachttijd ook tijdelijk gestart. Zodra de stationverbinding succesvol is, wordt het AP automatisch uitgeschakeld en blijft alleen de thuis-WiFi actief. Na een succesvolle stationverbinding wordt mDNS geadverteerd als `smartmatrix.local`.

## Bericht

`POST /api/v1/message` accepteert `title`, `message`, `duration` in seconden, `color`, `alignment` (`left`, `center`, `right`), `priority` en optioneel `layoutId`. Succes geeft `202 Accepted`; het bericht wordt direct op de matrix gerenderd en keert na de looptijd terug naar de actieve kloklayout. Een lagere prioriteit dan een lopende melding wordt geweigerd met `409 Conflict`.

```json
{"title":"WASMACHINE","message":"KLAAR","duration":20,"color":"#00FF00","alignment":"center","priority":50}
```

## Weer

`PUT /api/v1/weather` accepteert een compact Home Assistant-snapshot:

```json
{
  "source": "home_assistant",
  "condition": "partlycloudy",
  "temperatureC": 18.4,
  "apparentTemperatureC": 17.9,
  "humidity": 71,
  "precipitationProbability": 20,
  "windSpeedKph": 12,
  "weatherCode": "Groen",
  "description": "Zwaar bewolkt",
  "forecast": "Enkele buien",
  "warning": "Veilig",
  "precipitationTodayProbability": 50,
  "precipitationTomorrowProbability": 80,
  "globalRadiationWm2": 0,
  "windDirection": "ZW",
  "sunState": "Onder de horizon",
  "observedAt": "2026-09-10T08:30:00+02:00"
}
```

De HACS-integratie maakt dit snapshot uit de geselecteerde `weather.*`-entity en optionele KNMI-sensors. De firmware bewaart het snapshot tijdens runtime; bij een ESP32-herstart detecteert HACS de uptime-reset en stuurt de actuele waarden opnieuw. Configuratie en layouts worden afzonderlijk persistent in NVS bewaard. De centrale builderlayout `clock-weather` toont de weercode en omschrijving in de kleur van de weercode, forecast, waarschuwing, temperatuur, wind in m/s en neerslagkans vandaag/morgen.

`GET /api/v1/weather` geeft de laatst ontvangen snapshot terug. Dezelfde data staat optioneel genest onder `weather` in `GET /api/v1/status`. Daarmee kun je controleren of Home Assistant werkelijk de verwachte waarden aanlevert:

```powershell
Invoke-RestMethod http://smartmatrix.local/api/v1/weather
Invoke-RestMethod http://smartmatrix.local/api/v1/status | ConvertTo-Json -Depth 5
```

De portal-layout `weather` gebruikt `temperatureC` voor de temperatuur en rekent `windSpeedKph` visueel om naar m/s. Het transportcontract blijft km/h; dit voorkomt providerafhankelijke eenheden in de HA-integratie. Op het dashboard zie je de laatste ontvangen conditie, temperatuur, windsnelheid, bron en timestamp.

Voor de fysieke matrix gebruikt de ingebouwde tekstfont de veilige notatie `15.5C`; het Unicode-gradensymbool wordt door de firmware uit oudere layouts verwijderd zodat het geen blokteken kan worden.

## Audio / Voice Assist

`GET /api/v1/audio` geeft de audio-capabilities en huidige Assist-status terug.
De live firmware initialiseert de ES7210-microfooncodec, ES8311-speakercodec en
I2S wanneer deze op de Waveshare ESP32-S3 RGB Matrix aanwezig zijn. Het
endpoint rapporteert onder andere `microphoneCount`, `inputLevel`,
`speakerConnected`, `transport` en `wakeWordEngine`.

De toekomstige acties zijn:

- `POST /api/v1/audio/assist/start` → start de lokale microfoon-hardwaretest;
- `POST /api/v1/audio/assist/stop` → beëindig de lokale capture-test;
- `POST /api/v1/audio/test` → speel een korte 440 Hz speaker-test af.
- `POST /api/v1/audio/play-url` met `{ "url": "http://...", "contentType": "audio/wav" }`
  → speel een lokaal Home Assistant WAV-bestand af via de ES8311-speaker.
- `POST /api/v1/audio/playback/stop` → stop actieve speakerweergave.
- `PUT /api/v1/audio/volume` met `{ "volume": 0..100 }` → stel het
  speakervolume in en bewaar dit in de deviceconfiguratie.

De lokale portal gebruikt deze endpoints via `DeviceApi`. In mock mode worden
dezelfde acties volledig gesimuleerd. De huidige firmware heeft nog geen
netwerktransport naar een Home Assistant Assist-pipeline en rapporteert daarom
bewust `transport: "none"`; wake-word-detectie rapporteert
`wakeWordEngine: "pending_esp_sr"` totdat ESP-SR/WakeNet en het Assist-transport
zijn toegevoegd.

Voorbeeld:

```json
{
  "available": true,
  "initialized": true,
  "microphoneCount": 2,
  "inputCodec": "ES7210",
  "outputCodec": "ES8311",
  "speakerConnected": true,
  "state": "IDLE",
  "inputLevel": 0,
  "volume": 35,
  "transport": "none",
  "wakeWordEngine": "pending_esp_sr"
}
```

Tijdens `LISTENING` wordt `inputLevel` bijgewerkt op basis van de ES7210-I2S
samplepiek. De Voice-pagina pollt dit niveau sneller zolang de microfoon-test
actief is, zodat spreken of klappen direct zichtbaar wordt in de meter.

## Overige endpoints

- `POST /api/v1/clear` → wis bericht, ga terug naar `CLOCK`.
- `GET /api/v1/logs` → laatste circa 100 logs.
- `POST /api/v1/restart` → `202 Accepted`, device herstart.

`device_id` is een stabiele eFuse-gebaseerde identificatie van de ESP32 en wordt door de Home Assistant-integratie gebruikt als device identifier. Het IP-adres blijft alleen het transportadres.

`faults` is een optioneel statusveld met foutcodes zoals `WIFI_OFFLINE`, `NTP_UNSYNCED`, `DISPLAY_OFFLINE` en `API_UNAVAILABLE`. De portal toont de eerste fout als gekleurd statusbolletje en gebruikt de korte labels onderin de matrix.

`PUT /api/v1/brightness` accepteert `{ "brightness": 0..100 }` en `PUT /api/v1/power` accepteert `{ "enabled": true|false }`.

`POST /api/v1/events` accepteert minimaal `source` en `type`, plus optioneel `layoutId`, `priority`, `duration` en `payload`. Het event wordt via dezelfde firmware-renderer op de matrix getoond en verloopt daarna naar de actieve kloklayout. `POST /api/v1/events/skip` keert terug naar `CLOCK`. `GET /api/v1/events/history` en `GET /api/v1/diagnostics` leveren softwarecontracten; event-persistentie en volledige embedded queue blijven vervolgstappen.

## Layouts

- `GET /api/v1/layouts` → opgeslagen versioned 128×64-layouts;
- `PUT /api/v1/layouts/{id}` → valideert en bewaart een volledige layout uit de builder;
- `DELETE /api/v1/layouts/{id}` → verwijdert een opgeslagen layout;
- `PUT /api/v1/layout` met `{ "layout_id": "clock-weather" }` → maakt een layout actief.

Clock-, weather- en system-layouts worden door de embedded `LayoutRenderer` gebruikt. Bericht- en event-layouts gebruiken `layoutId` en lezen waarden uit `payload`; zo blijven dezelfde layoutbestanden bruikbaar in portal, mock device en ESP32.

## Automatische helderheid en tijd

De firmware gebruikt `Europe/Amsterdam` met automatische CET/CEST-zomertijd. `display.scheduleEnabled` en `display.brightnessSchedule` bepalen de actieve helderheid; de laatste schedule-entry vóór de lokale tijd is actief en de lijst loopt over middernacht door. `maxBrightness` begrenst iedere schedulewaarde. Bij tijdelijk verlies van WiFi blijft de laatst geldige kloktijd doorlopen.

De portal gebruikt uitsluitend `DeviceApi`; `MockDeviceApi` en `Esp32DeviceApi` houden UI en transport los van elkaar.

## Home Assistant

De optionele HACS-integratie staat in `custom_components/smart_matrix_display/`. Voeg elk display via de config flow toe met IP-adres/hostnaam. De integratie maakt status-entiteiten en de services `smart_matrix_display.send_message`, `smart_matrix_display.send_weather`, `smart_matrix_display.send_p2000`, `smart_matrix_display.clear_display` en `smart_matrix_display.restart` beschikbaar. Zie [`docs/home-assistant.md`](home-assistant.md).

## Runtime event queue v1 (firmware 1.6.0-dev)

`GET /api/v1/capabilities` meldt eventQueue, cancelEvent, heldEvents en
temporaryPreview. `GET /api/v1/status` voegt event_queue_version,
active_event_ids, active_event en event_queue toe. Het event-ID blijft gelijk
wanneer een held event wordt onderbroken en hervat. Status/history bevatten
metadata, geen volledige event-payloads.

`POST /api/v1/events` ondersteunt optionele id (idempotent zolang actief of
queued), hold (blijft actief tot cancel/clear/skip), ttl (seconden, standaard
duration+300), interruptible en resumeAllowed. Queue: 8 wachtenden; FIFO
bij gelijke prio; alleen hogere prioriteit onderbreekt. Bij overflow vervalt
een nieuw event met gelijke/lagere prioriteit, of wordt het nieuwste laagste
event vervangen door een hogere prioriteit. Maximaal 40 historierecords,
in RAM. Geen event-herstel na reboot.

`POST /api/v1/events/cancel` met {"id":"ha-layout:doorbell"} annuleert
het actieve of wachtende event met dat ID. `skip` slaat alleen actief over,
`clear` leegt alles. `POST /api/v1/layouts/show` accepteert layout_id,
id, duration, priority, hold, payload; activeLayoutId blijft onveranderd.
Preview-events (source portal, type layout_preview) mogen het tijdelijke
layoutobject via previewLayout meesturen zonder NVS te wijzigen.
Geaccepteerde response bevat disposition DISPLAYED, QUEUED of DUPLICATE.
Eventqueues worden niet gebruikt als primaire alarmvoorziening.

## Doorlopende sensorwaarden vanaf firmware 1.6.3

`GET /api/v1/status` meldt `live_sensor_updates` wanneer sensorwaarden tijdens
een melding ververst kunnen worden. Gebruik `POST /api/v1/events/sensors`
met een bestaand `ha-layout:`-event-ID en een `values`-object. De waarden zijn
strings. De integratie begrenst ze op 80 Unicode-tekens en de firmware op
320 bytes per waarde. Een leeg object activeert de vervangende tekst. De firmware
ververst alleen bestaande HA-layoutevents en begrenst het aantal velden en de
totale berichtgrootte.

```json
{"id":"ha-layout:energy","values":{"temperature":"21.5"}}
```

De response bevat `updated`. Een verlopen, geannuleerd of onbekend event geeft
`false` en wordt niet opnieuw gestart. Alleen `payload.sensors` verandert.
Prioriteit, looptijd, TTL en wachtrijpositie blijven gelijk. De status bevat
`sensorRevision` voor controle van een wijziging, zonder de sensorwaarden in
status of historie te publiceren. Het endpoint gebruikt dezelfde vertrouwde
LAN-verbinding als de overige meldings-API. Voor volledige API-authenticatie
is verdere ontwikkeling nodig.

## Opslag- en geheugendiagnostiek

`GET /api/v1/diagnostics` bevat ook `nvsUsedEntries`, `nvsFreeEntries`,
`nvsTotalEntries`, `largestHeapBlock` en `storageError`. Een opslagfout maakt
onderscheid tussen onvoldoende werkgeheugen en een NVS-fout. De velden bevatten
geen configuratiewaarden of berichtinhoud.
