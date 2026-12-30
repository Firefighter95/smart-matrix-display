# Layouts

Layouts zijn versioned JSON-objecten met altijd een logische resolutie van 128×64. Het contract staat in `shared/schemas/layout.schema.json`.

Elementen gebruiken integer `x`, `y`, `width`, `height` en `zIndex`. Dynamische tekst kan `{{title}}`, `{{message}}`, `{{time}}`, `{{date}}`, `{{priority}}`, `{{source}}`, `{{location}}`, `{{street}}`, `{{place}}`, `{{discipline}}`, `{{units}}`, `{{temperature}}` en `{{entity_state}}` gebruiken.

Default layouts zijn aanwezig voor:

- Clock Minimal, Classic, Compact en Weather
- Generic Message
- Alert
- Doorbell
- P2000 Generic, Brandweer, Ambulance, Politie en Lifeliner/MMT
- Timer
- System message

De bestaande `ClockConfig.elements` worden door `migrateClockToLayout()` naar een generiek layoutmodel gemigreerd. De legacyconfiguratie wordt niet stilzwijgend verwijderd.

## P2000-meldingen op de fysieke matrix

De firmware bevat drie compacte P2000-layouts die direct via de API en de
HACS-service `smart_matrix_display.show_event` gebruikt kunnen worden:

- `p2000-fire-p1`: zwarte achtergrond (`#000000`) en rode rand (`#FF0000`);
- `p2000-fire-p2`: zwarte achtergrond (`#000000`) en oranje rand (`#FF8C00`);
- `p2000-generic`: donkere cyaan achtergrond en cyaan rand.

De P1- en P2-rand staat op `x=1`, `y=1`, is `126×62` pixels groot en
`2` pixels dik. De tekstregels en dynamische gegevens blijven ongewijzigd.

De brandweer-layout toont geen overbodige disciplinekop. De gegevens worden
verdeeld over vaste matrixregels: prioriteit, incidentsoort, gespreksgroep,
straat, plaats en voertuig(en). Regels zijn bewust kort omdat
de matrixfont ongeveer 20 tekens per regel kan tonen. Langere teksten kunnen
later met pagina's of scrollen worden uitgebreid.

De aanbevolen payloadvelden zijn `priority`, `incidentType`, `group`, `street`,
`place` en `vehicleNumbers`. De HA-automation leidt `BMD-01` en zes-cijferige
voertuignummers automatisch uit de ruwe melding af wanneer deze velden niet
apart worden aangeleverd.

In het eventcontract gebruikt de firmware `layoutId` (camelCase). De HACS-
service accepteert `layout_id` en zet dit automatisch om, zodat bestaande Home
Assistant-automations compatibel blijven.

Layouts worden op de ESP32 per layout opgeslagen in afzonderlijke NVS-items.
Daarmee worden meerdere layouts niet meer beperkt door één grote NVS-string.
