# Software-architectuur

Home Assistant, het webportal en externe automatiseringen benaderen de
versiegebonden `/api/v1`-routes van het display. Bestaande P2000-acties blijven
via de Home Assistant-integratie werken. Er is geen zelfstandige P2000-feed
op het apparaat.

## Meldingen op de firmware

`MessageScreen` valideert en bewaart de meldingsinhoud. De pure C++ `EventQueue`
beheert de prioriteit, acht wachtenden, onderbreken, resterende duur, TTL en
vasthouden tot uitschakelen. Hij bewaart veertig metadataregels voor diagnose.
Berichtinhoud en sensorwaarden komen niet in de historie terecht.

`LayoutRenderer` tekent de opgeslagen layout of een tijdelijke preview via
`IDisplayOutput` naar het HUB75-paneel. De klok en weerklok gebruiken dezelfde
renderer. De Waveshare GPIO-mapping en het 128×64-paneelprofiel staan in
`hardware_config.h`. De productieconfiguratie gebruikt de eerder op het paneel
gevalideerde mapping.

## Home Assistant

Iedere opgeslagen HA-meldingslayout kan een schakelaar krijgen. De firmware
houdt de actieve en wachtende event-ID's bij, zodat de schakelaar zijn toestand
uit het apparaat leest. De standaard notify-entiteit gebruikt dezelfde route
als de bestaande berichtactie. Unieke ID's van bestaande entiteiten blijven
behouden.

Sensorbindingen lezen alleen expliciet toegestane sensor- en binary_sensor-
entiteiten. Firmware 1.6.3 kan hun waarden in een bestaande melding vervangen.
Duur, prioriteit en wachtrijpositie blijven daarbij gelijk. De integratie
bundelt snelle wijzigingen en meldt zijn callbacks af bij het verwijderen
van de entiteit.

De audiofase converteert korte MP3/WAV-fragmenten op de HA-server. Het display
haalt het WAV-resultaat eenmalig op van een tijdelijk lokaal adres. De
Assist-blueprint gebruikt de bestaande spraakassistent en notify-entiteit.
Native microfoontransport naar een Assist-pipeline blijft een volgende fase.

## Portal en simulator

`DeviceApi` vormt de grens tussen de React-interface en het apparaat. De
simulator gebruikt de TypeScript-modellen uit `shared/schemas/models.ts`.
C++- en TypeScript-tests controleren dezelfde belangrijke wachtrijscenario's.
De volledige regel- en profieluitvoering bestaat momenteel alleen in de
simulator. De firmware bewaart die configuratie, maar voert nog niet alle
acties uit. Ook uitgebreide fonts en volledige pixelpariteit zijn nog werk.

## Opslag en updates

Grote JSON-bomen voor configuratie en API gebruiken bij voorkeur PSRAM. Als
dat niet beschikbaar is, valt de allocator terug op het overige werkgeheugen.
Zo blijft meer intern RAM over voor WiFi en flashbewerkingen.

Vanaf 1.6.4 staat de basisconfiguratie in een NVS-blob. De firmware leest ook
het oude tekstformaat en zet dit bij de eerste geslaagde save om. De JSON-
export en de layoutinhoud blijven gelijk. De blob vermijdt de eis dat de hele
basisconfiguratie in een aaneengesloten reeks NVS-entries past.

Gewijzigde layouts krijgen een inactief NVS-slot. De basisconfiguratie met de
slotkeuze wordt als laatste opgeslagen. Een mislukte write houdt de oude
configuratie actief. Er zijn tests voor oude opslag, volle opslag, wijzigen,
herstart en herstel. Een echte stroomonderbreking tijdens een flashwrite is
niet gesimuleerd op het fysieke display.

Vanaf firmware 1.6.6 gebruiken gewijzigde layouts de binaire banken `x`/`y`.
De oude stringbanken `l`/`b` blijven leesbaar en worden voor ongewijzigde
layouts behouden. De nieuwe kopie wordt teruggelezen vóór de slotmap wordt
gecommitteerd. Oude actieve kopieën worden pas na die commit verwijderd.
Zie [layoutopslag](layout-storage.md) voor de fragmentatiefout en herstel.

HTTP-OTA controleert een lokaal ingestelde sleutel en de exacte bestandsgrootte.
De app wisselt tussen twee partities. Het LittleFS-image heeft één partitie.
De uploader bewaart de configuratie, controleert het apparaat-ID en vergelijkt
na de herstart de configuratie en portalbestanden. Zie [OTA](ota.md) voor de
procedure en de resterende beperkingen van netwerkbeveiliging en rollback.

Vanaf 1.6.5 bewaart `ApiSecurity` een afzonderlijke verificatiehash en
verplichtingsvlag in één NVS-blob. Alle gewone API-routes gebruiken dezelfde
toegangscontrole. De controle staat ook vóór bodybuffers en OTA-writes.
Sleutelbeheer heeft een afzonderlijke beheerheader en blijft beschikbaar voor
herstel. De standaard compatibiliteitsmodus behoudt bestaande HA-clients.
Origin- en Host-controles beschermen browseraanvragen; het herstel-AP heeft
een lokaal gegenereerd wifiwachtwoord. Zie [beveiliging](security.md).
