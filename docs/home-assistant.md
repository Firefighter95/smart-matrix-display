# Home Assistant / HACS

## Compatibiliteitsfix 1.5.3

De entity-platforms gebruiken officiële Home Assistant `EntityDescription`-objecten. Bestaande unique-ID's, entity keys, device registration en config entries blijven daarbij behouden.

Smart Matrix Display bevat een lokale Home Assistant custom integration die via HACS kan worden geïnstalleerd. De integratie communiceert rechtstreeks met iedere ESP32 over het lokale netwerk via `/api/v1/`.

## Installatie via HACS

1. Open HACS in Home Assistant.
2. Kies **Integrations**.
3. Open het menu rechtsboven en kies **Custom repositories**.
4. Voeg toe:

   ```text
   https://github.com/Firefighter95/smart-matrix-display
   ```

5. Kies type **Integration**.
6. Installeer **Smart Matrix Display** en herstart Home Assistant.
7. Ga naar **Settings → Devices & services → Add integration**.
8. Zoek **Smart Matrix Display**.
9. Vul het IP-adres of de hostnaam, poort en optionele API-token in.
10. Selecteer optioneel jouw bestaande Home Assistant `weather.*`-entity.

Herhaal de configuratiestroom voor ieder display. Elk IP-adres wordt een afzonderlijk Home Assistant-device. Geef bij het toevoegen een herkenbare naam, bijvoorbeeld `Matrix woonkamer`, `Matrix keuken` of `Matrix kantoor`.

## Beschikbare entities

Per display worden status-entiteiten aangemaakt voor:

- online-status;
- NTP/tijdsynchronisatie;
- displaymodus;
- helderheid;
- WiFi RSSI;
- uptime;
- firmwareversie;
- resolutie;
- actieve layout en profiel;
- queue-lengte, heap, PSRAM, hardware-/paneelprofiel, scanrijen en pinmapping;
- IP-adres, hostnaam en display-enabled status;
- actuele weerdata: conditie, temperatuur en windsnelheid in m/s wanneer een `weather.*`-entity is gekoppeld.

Daarnaast zijn knoppen beschikbaar voor **Clear display** en **Restart**.

De ingebouwde speaker verschijnt per display ook als een Home Assistant
`media_player`. Deze ondersteunt volume instellen, stoppen en afspelen van
lokale Home Assistant-media. Daardoor kan dezelfde speaker voor TTS- en Assist-
aankondigingen worden gebruikt.

Voor bediening vanuit het dashboard zijn ook beschikbaar: een brightness-number, een power-switch en select-entiteiten voor het actieve layout en profiel. De layout/profile-selecties gebruiken het gedeelde `/api/v1/`-contract; firmwareondersteuning voor persistente layout/profile-opslag volgt nog.

## Berichten sturen

Gebruik de service `smart_matrix_display.send_message`. Omdat de service een Home Assistant-device-target gebruikt, kun je één display, meerdere displays of een groep selecteren.

Voorbeeld voor één display:

```yaml
action:
  - action: smart_matrix_display.send_message
    target:
      device_id: 0123456789abcdef0123456789abcdef
    data:
      title: WASMACHINE
      message: KLAAR
      duration: 20
      color: "#00FF00"
      alignment: center
      priority: 50
```

Voor meerdere displays voeg je meerdere `device_id`-waarden toe:

```yaml
action:
  - action: smart_matrix_display.send_message
    target:
      device_id:
        - 0123456789abcdef0123456789abcdef
        - fedcba9876543210fedcba9876543210
    data:
      message: Deur staat open
      duration: 15
      color: "#FFAA00"
```

Ook beschikbaar:

- `smart_matrix_display.clear_display`
- `smart_matrix_display.restart`
- `smart_matrix_display.send_weather`
- `smart_matrix_display.send_p2000`
- `smart_matrix_display.send_alert`
- `smart_matrix_display.show_layout`
- `smart_matrix_display.show_event`
- `smart_matrix_display.set_brightness`
- `smart_matrix_display.set_power`
- `smart_matrix_display.set_layout`
- `smart_matrix_display.set_profile`
- `smart_matrix_display.skip_event`

### Aankondigingen via de speaker

Gebruik hiervoor de standaard Home Assistant TTS-actie. De exacte TTS-entity
hangt af van de geïnstalleerde provider, bijvoorbeeld Piper:

```yaml
action:
  - action: tts.speak
    target:
      entity_id: tts.piper
    data:
      media_player_entity_id: media_player.matrix_slaapkamer_speaker
      message: "Attentie, de voordeur is geopend."
      language: nl
```

De eerste embedded audiofase accepteert WAV PCM via lokaal HTTP. Gebruik daarom
een TTS-provider die WAV uitvoert en zorg dat Home Assistant en het display op
hetzelfde netwerk zitten. De native wake-word- en volledige Assist-transportlaag
wordt in een volgende fase toegevoegd.

`send_p2000` wordt als structured event met bron `p2000` en type `dispatch` verstuurd. Daardoor blijven discipline-, straat-, plaats-, regio-, capcode-, units- en incidentgegevens beschikbaar voor regels en layouts. `send_alert` gebruikt dezelfde event-engine met bron `home_assistant` en type `alert`.

## Weer vanuit Home Assistant

De integratie leest geen weerprovider en geen thuisadres zelf uit. Je selecteert tijdens het toevoegen de bestaande HA-weatherentity die al aan jouw thuislocatie gekoppeld is, bijvoorbeeld `weather.home`. Home Assistant weather entities leveren actuele conditie en meetwaarden als state en attributen; de integratie normaliseert temperatuur naar °C en windsnelheid naar km/h voordat het snapshot naar het display wordt gestuurd. [Home Assistant weather entity](https://www.home-assistant.io/integrations/weather)

Bij meerdere displays kun je dezelfde `weather.home`-entity bij ieder display selecteren. Een wijziging in de weatherentity wordt dan naar alle gekoppelde displays doorgestuurd. Je kunt ook handmatig pushen:

```yaml
action:
  - action: smart_matrix_display.send_weather
    target:
      device_id:
        - DISPLAY_DEVICE_ID_1
        - DISPLAY_DEVICE_ID_2
    data:
      weather_entity_id: weather.home
```

Weerforecasten worden in Home Assistant via `weather.get_forecasts` opgehaald en zijn geen gewone state-attributen. De eerste Smart Matrix weather-layout gebruikt daarom de actuele snapshot; forecast-layouts kunnen later worden toegevoegd. [Home Assistant weather forecasts](https://www.home-assistant.io/integrations/weather)

### Controleren welke weerdata aankomt

Open in de browser `http://smartmatrix.local/api/v1/weather` of gebruik in PowerShell:

```powershell
Invoke-RestMethod http://smartmatrix.local/api/v1/weather | ConvertTo-Json
```

Een geslaagde snapshot bevat minimaal `temperatureC` en `condition`, bijvoorbeeld `18.4` en `partlycloudy`; `windSpeedKph` wordt op het display en in Home Assistant als m/s gepresenteerd. In het portal-dashboard verschijnt de kaart **Ontvangen weerdata** met de laatst ontvangen waarden. Zie je `available: false` of `Geen data`, controleer dan de gekozen `weather.*`-entity en voer `smart_matrix_display.send_weather` eenmalig handmatig uit.

## P2000 via Home Assistant

De integratie hoeft niet afhankelijk te zijn van één specifieke P2000/HACS-integratie. Je bestaande P2000-integratie kan een state- of event-trigger gebruiken en daarna `smart_matrix_display.send_p2000` aanroepen.

Voorbeeld als de P2000-integratie een sensor bijwerkt:

```yaml
alias: P2000 naar matrix
triggers:
  - trigger: state
    entity_id: sensor.p2000_melding
conditions:
  - condition: template
    value_template: >-
      {{ trigger.to_state is not none and
         trigger.to_state.state not in ['unknown', 'unavailable', ''] }}
actions:
  - action: smart_matrix_display.send_p2000
    target:
      device_id:
        - DISPLAY_DEVICE_ID_1
        - DISPLAY_DEVICE_ID_2
    data:
      title: P2000
      message: "{{ trigger.to_state.state }}"
      location: "{{ trigger.to_state.attributes.location | default('', true) }}"
      capcode: "{{ trigger.to_state.attributes.capcode | default('', true) }}"
      duration: 30
      color: "#FF3B30"
      priority: 90
```

De exacte entity-ID en attribuutnamen kunnen per P2000-integratie verschillen. Controleer deze in **Settings → Developer tools → States**. De service ondersteunt meerdere device-targets, zodat één melding gelijktijdig naar meerdere matrixdisplays kan worden gestuurd.

## API-token

De config flow accepteert een API-sleutel en stuurt die als
`X-Smart-Matrix-Token`. Vanaf firmware 1.6.5 kan deze sleutel verplicht worden.
De standaard compatibiliteitsmodus houdt bestaande koppelingen werkend.
Stel eerst dezelfde displaysleutel in via **Opnieuw configureren** en zet
daarna pas de verplichting aan op het display. Bij een HTTP 401 vraagt HACS
om opnieuw aanmelden. Die flow behoudt dezelfde entiteiten, sensorselecties
en weerinstellingen. Gebruik geen Home Assistant long-lived access token op
de ESP32. Zie [API-beveiliging en herstel](security.md).

## Meerdere displays

De integratie gebruikt één config entry per fysieke display. De stabiele device-identificatie komt uit de ESP32 `device_id` (eFuse MAC-gebaseerd), niet uit het IP-adres. Daardoor kan een display later naar een ander IP-adres worden verhuisd zonder dat Home Assistant een nieuw device hoeft aan te maken.

## Versie-status

De HACS-integratie en de HA-services staan in GitHub. De actuele firmware ondersteunt de weather-snapshot, weerweergave en controle via `/api/v1/weather`; verdere forecast- en alert-layouts kunnen later via hetzelfde contract worden toegevoegd.

## 1.6.0 ontwikkelversie: vaste layouts als schakelaars (nieuwe firmware vereist)

Sla in de layoutbuilder een meldingslayout op. Onder **Home Assistant** kies je
Automatisch, Schakelaar maken of Niet tonen. Bij Automatisch worden
`home_assistant`-layouts en statische alert/generic_message-layouts zichtbaar.
Je kunt elke andere layout expliciet opt-in geven. De HACS-integratie ontdekt
opgeslagen layouts tijdens de statuspoll (normaal binnen 30 seconden).

- **Duur 0:** aan tot de schakelaar uitgezet wordt (events worden niet
  hersteld na reboot). Andere duur: automatisch uit zodra het event verlopen is.
- **Deurbel:** standaard 15 seconden; andere vaste layouts standaard duur 0
  en prioriteit 60. Pas beide per layout aan.
- Zet voor belangrijke meldingen een hogere prioriteit. Aan betekent actief
  of in de wachtrij; de attributen `displaying` en `queued` maken dat onderscheid.
- Uit annuleert uitsluitend het event van die ene layout. Schakelaars worden
  automatisch unavailable wanneer de layout niet meer is opgeslagen. De
  bestaande power switch, services en entity unique IDs blijven gelijk.
- Schakelaars vereisen event_queue_version=1; oudere firmware toont ze niet.

Voorbeeld van een actie (gebruik de werkelijke entity uit je eigen HA):

```yaml
action: switch.turn_on
target:
  entity_id: switch.matrix_doorbell
```

Dynamische berichten via de standaard Home Assistant notify-entity:

```yaml
action: notify.send_message
target:
  entity_id: notify.matrix_display
data:
  title: "WASMACHINE"
  message: "De was is klaar"
```

De notify-entity gebruikt 20 seconden en prioriteit 50. De bestaande
`smart_matrix_display.send_message` blijft beschikbaar voor eigen duur/kleur.
Bij `show_event` zijn source en event_type optioneel (defaults home_assistant
en message). `show_layout` toont een opgeslagen layout tijdelijk; gebruik
`set_layout` voor de permanente idle-layout. Dit corrigeert de voormalige
firmware-implementatie waarin show_layout stilzwijgend activeLayoutId wijzigde.

Op 27 december 2026 zijn schakelaars, tijdsduur, een P2000-testmelding,
notify en terugkeer naar de weerklok gecontroleerd op het display vanuit een
aparte Home Assistant-instantie. De beschikbaarheid op de eigen HA-installatie
moet na de automatische HACS-update nog worden bevestigd. Gebruik Smart Matrix nooit als enige primaire alarmering.

### Sensorwaarde bij inschakelen

Open de integratie en kies opnieuw configureren. Geef onder toegestane sensoren
per display aan welke sensor- en binary_sensor-entiteiten mogen worden gelezen.
Vul in de layoutbuilder bij een dynamisch tekstvak dezelfde entiteits-ID in,
bijvoorbeeld `sensor.temperatuur`. Schakel de layout in als HA-schakelaar en sla op.
De integratie leest de tekstwaarde zonder attributen. Bij een ontbrekende,
niet-toegestane of onbeschikbare sensor verschijnt de ingestelde vervangende tekst.
Vanaf firmware en integratie 1.6.3 ververst een sensorwijziging ook een actieve
of wachtende layout. De duur en prioriteit blijven gelijk. Snelle wijzigingen
worden per layout gebundeld met maximaal twee verzendingen per seconde.
Op oudere firmware blijft de waarde een momentopname bij het inschakelen.

### Audio en Assist vanaf integratie 1.6.2

De mediaspeler zet korte MP3- en WAV-aankondigingen via Home Assistant om voor
het display. Een fragment mag maximaal acht seconden duren. De bron mag maximaal
4 MB zijn. De [Voice Assist-handleiding](voice-assist.md) beschrijft TTS,
netwerkbereikbaarheid en de Nederlandse Assist-blueprint. De blueprint moet
apart als automatisering worden toegevoegd. Bestaande automatiseringen worden
niet aangepast.
