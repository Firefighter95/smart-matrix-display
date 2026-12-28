# Feature status

**Laatste inventarisatie:** 11 september 2026  
**Baseline:** software-RC-fasen tot en met `728f00e`

Statussen:

- **DONE** — implementatie, relevante lokale checks en documentatie zijn aanwezig.
- **PARTIAL** — basis werkt, maar productie- of UI-delen ontbreken.
- **BLOCKED_HARDWARE** — alleen echte paneelvalidatie/paneelspecifieke timing ontbreekt.
- **PLANNED_LATER** — bewust doorgeschoven.

## P0-basisplatform

| Onderdeel | Status | Code/bewijs | Resterend |
|---|---|---|---|
| GitHub source of truth | DONE | `main`, `.github/workflows/` | Per fase blijven pushen |
| Portal lokaal/mock | DONE | `portal/`, `MockDeviceApi` | 24-uurs soak test |
| Responsive dark UI | DONE | `portal/src/styles.css` | Mobiele builder verder verfijnen |
| Gedeelde 128×64 preview | DONE | `MatrixPreview`, `renderers.ts` | Golden-frame tests |
| Dashboard / display / clock / messages | DONE | `portal/src/pages/` | Embedded runtime endpoints |
| Weerklok | DONE | Weather layout + HA snapshot | Forecasts/alerts later |
| Brightness schedule | PARTIAL | `DisplayPage`, `profiles.ts` | Profile UI en firmwarecontrol |
| Shared schemas | DONE | `shared/schemas/models.ts` + JSON schemas | C++ parser volgt later |
| Config migratie | PARTIAL | browser migration + ESP32 schema v2 normalisatie | Volledige layout/profile migratie |
| Hardware test firmware | DONE | `hardware-validation` environment + `hardware_validation.cpp` | Paneel fysiek bevestigen |
| Display output HAL | DONE | `display_output.h/.cpp` | Mock niet aan fysieke firmwareloop gekoppeld |
| Production HUB75 renderer | BLOCKED_HARDWARE | HAL is aanwezig; validation patterns actief | Pin/scan/RGB/timing en fysieke framecontrole |

## Builder en layouts

| Onderdeel | Status | Code/bewijs | Resterend |
|---|---|---|---|
| Bestaande klokbuilder behouden | DONE | `ClockPage.tsx` | Legacypad behouden |
| Generiek `LayoutModel` | DONE | `models.ts`, `layout.schema.json` | Firmwareparser |
| Migratie klok → layout | DONE | `migrations.ts` | Migratie op echte opgeslagen configs testen |
| Layout Library | DONE | `LayoutsPage.tsx` | Import confirmation en schemafouten UI |
| Default layouts/templates | DONE | `createDefaultLayouts()` | Meer iconvarianten later |
| Add/select/move/delete/duplicate | DONE | `LayoutBuilderPage.tsx` | Multi-select later |
| Resize/properties/z-index | DONE | Builder inspector | Visuele resize handles |
| Pixelgrid/snap/zoom | DONE | Builder + `MatrixPreview` | Pan/fijnere snap later |
| Keyboard nudging | DONE | Pijltjes/Shift+pijltjes | Volledige focus-audit |
| Import/export | PARTIAL | JSON Library flow | Validatie/confirmation modal |
| Dynamic variables | DONE | `variables.ts` + generic renderer | HA live entity binding |
| Generic renderer | PARTIAL | `drawLayout()` | ESP32-renderer en font parity |

## Event Engine, rules en profiles

| Onderdeel | Status | Code/bewijs | Resterend |
|---|---|---|---|
| Versioned eventschema | DONE | `event.schema.json`, `DisplayEvent` | C++ parser |
| Event Engine | DONE | `portal/src/engine/eventEngine.ts` | Embedded runtime |
| Priority queue | DONE | bounded queue + overflow | Persistente queue niet nodig na reboot |
| Interruption/resume/expiration | DONE | engine + Vitest scenario | Alleen mock/software bewezen |
| Event history | PARTIAL | bounded mock history + Events page | Replay-knop en firmware history |
| Rule Engine | PARTIAL | `rules.ts` + schema + tests | Visuele Rule Builder |
| Rule tester/debugger | PARTIAL | Raw event debugger | Match-resultaten visueel uitbreiden |
| Profiles | PARTIAL | default profiles + brightness resolver | Profile editor en firmware runtime |
| Night/Away behavior | PARTIAL | profile model en sleep helpers | UI/simulator controls |
| Idle rotation | PARTIAL | `idleRotation` model | Simulator clock/time acceleration |

## HACS / Home Assistant

| Onderdeel | Status | Code/bewijs | Resterend |
|---|---|---|---|
| HACS-installatie/config flow | DONE | `custom_components/smart_matrix_display/` | Geen breaking domainwijziging |
| Meerdere displays | DONE | één config entry/device per display | End-to-end echte devices |
| Status/binary/button entities | DONE | `sensor.py`, `binary_sensor.py`, `button.py` | Runtime event sensors |
| Brightness/power/layout/profile controls | PARTIAL | `number.py`, `switch.py`, `select.py`, services | Firmwarepersistente runtime-selectie |
| Existing message/weather/P2000 services | DONE | `services.yaml`, `__init__.py`, structured event payload | PagerMon-adapter |
| `show_layout` / `show_event` | PARTIAL | API-client + services + shared contract | Firmware layout persistence/runtime |
| HA event → mock Event Engine | DONE | contract, HACS services en mock API | Embedded queue/render parity |

## P2000, diagnostics en operations

| Onderdeel | Status | Code/bewijs | Resterend |
|---|---|---|---|
| Structured P2000 model | DONE | Events presets, `docs/p2000.md` | PagerMon-adapter |
| P2000 discipline layouts | DONE | default layouts FIRE/AMBULANCE/POLICE/MMT | KNRM/OTHER templates |
| P2000 simulator/burst | DONE | Events page | History replay |
| Logging ringbuffer | PARTIAL | firmware/mock logs, uitgebreide categorieën | Persistente/eventgerichte firmwarelogs |
| Diagnostics page | PARTIAL | System page + mock diagnostics API | Volledige portalweergave |
| OTA UI | PARTIAL | System page/mock upload state | Firmware validation/rollback |
| Persistence abstraction | PARTIAL | mock localStorage, firmware Preferences | Gedeelde IConfigStore-contracten |
| API token/rate limiting | PARTIAL | HACS tokenheader | Firmware enforcement |
| WiFi reconnect/NTP fallback | PARTIAL | bestaande firmware managers | Fallback AP/mDNS configureren |
| REST API v1 | PARTIAL | legacy routes + JSON body handlers + statusdiagnostics | Embedded event/layout/profile persistence |

## Enige toegestane hardware-blockers

- exacte HUB75-pinmapping;
- 1/32 scan/addressing en eventuele E-line;
- fysieke RGB-order/orientatie;
- panel-specific driver quirks en timing;
- fysieke brightness/ghosting/framevalidatie;
- echte OTA flash- en langdurige ESP32/WiFi-soaktest.

De controller-GPIO-defaults zijn inmiddels officieel geverifieerd tegen de Waveshare Arduino-bron. De resterende blokkade gaat uitsluitend over paneelgedrag: scan/addressing, RGB-order, FM6124-family gedrag, E-line en fysieke framekwaliteit.

## Volgende softwarefase

1. Hardware validation firmware op het echte paneel uitvoeren.
2. Profile/rule/editor en event replay in portal uitbreiden.
3. Golden-frame, malformed-input en accelerated soak tests toevoegen.
4. RC-artifacts en `v1.0.0-rc.1` workflow voorbereiden.

## 27 december 2026 — ontwikkeling richting 2.0

- De firmware bewaart maximaal acht wachtenden en veertig historieregels.
  De portal simuleert vasthouden, TTL, onderbreken en hervatten met resterende tijd.
- HACS 1.6.1 biedt schakelaars, optionele sensormomentopnamen en notify per display.
- De builder ondersteunt een tijdelijke preview, pictogrammen, knipperen en lagen.
- Gewijzigde layouts krijgen een inactief NVS-slot. Het opslaan van de
  basisconfiguratie met de slotkeuze is de laatste stap. De grens is 32 layouts
  en de vrije ruimte in NVS kan eerder opraken.
- HTTP-OTA vereist een lokaal geconfigureerde sleutel en exacte bestandsgrootte.
  Zie [OTA](ota.md). De microfoontest stopt na maximaal dertig seconden.
- Nog te valideren of ontwikkelen zijn stroomuitval tijdens flashwrites,
  volledig beveiligde provisioning, automatische rollback, profiel- en
  regeluitvoering op het apparaat, uitgebreide fonts,
  native Assist-transport, wake word en een duurtest op fysieke hardware.

## Audio en Assist via Home Assistant 1.6.2

- Korte MP3/WAV-fragmenten worden op de HA-server omgezet en eenmalig aan het
  display aangeboden. HTTPS-downloads gebruiken de ingestelde HA-origin.
- De Nederlandse Assist-blueprint stuurt tekst naar de gekozen notify-entiteit.
- Conversie en aflevering aan de echte decoder zijn met een stil fragment
  gecontroleerd. De eigen HA-provider en hoorbare weergave zijn nog te testen.
- De automatische HACS-installatie en de beschikbaarheid van nieuwe entiteiten
  op de eigen HA-server zijn niet uitgelezen. Firmware en portal zijn wel online.

## Doorlopende sensorbindingen 1.6.3

- Actieve en wachtende HA-layouts ontvangen wijzigingen van toegestane sensoren.
  De integratie leest alleen de tekstwaarde en bundelt snelle wijzigingen.
- Sensorupdates wijzigen de bestaande melding zonder herstart of verlenging.
  Onbeschikbare sensoren activeren de vervangende tekst.
- Oudere firmware blijft de waarde bij inschakelen gebruiken. De integratie
  meldt zich af voor sensorwijzigingen wanneer de entiteit wordt verwijderd.

- De sensorroute is op het display getest met een tijdelijke HA-weergave van
  een bestaande layout. Sensorwijzigingen, de vervangende tekst, automatisch
  uitschakelen, wachten en hervatten zijn gecontroleerd zonder de opgeslagen
  layout te wijzigen.
- Grote configuratiebomen gebruiken bij voorkeur PSRAM. De diagnose vermeldt
  ook vrije NVS-entries, het grootste vrije RAM-blok en de laatste opslagfout.

## NVS-opslag 1.6.4

- De basisconfiguratie gebruikt een NVS-blob, zodat vrije ruimte over meerdere
  pagina's bruikbaar is. De eerdere JSON-tekst wordt bij de eerste geslaagde
  save gemigreerd. De export blijft hetzelfde JSON-formaat.
- De slotkeuze wordt als laatste gecommitteerd. Oude layoutkopieën worden
  pas verwijderd wanneer ze niet meer door de geldige configuratie worden gebruikt.
- Hosttests controleren oude configuratie, migratie, een mislukte blobwrite,
  opnieuw starten en herstel. Firmware ouder dan 1.6.4 kan de nieuwe basis
  niet lezen. Zie [OTA en herstel](ota.md).

## Beveiligingsfase 1.6.5

- Een afzonderlijke API-sleutel kan eerst worden opgeslagen en geverifieerd,
  voordat verplichte toegang wordt ingeschakeld. Compatibiliteitsmodus is
  de standaard. De uitrol wijzigt de bestaande HA-configuratie niet.
- Alle gewone API-routes hebben dezelfde toegangscontrole; beheer gebruikt
  de afzonderlijke OTA-beheersleutel. Import en display-reset wijzigen die
  beveiligingsinstelling niet. Beschadigde opslag wordt niet onbeveiligd.
- Browser-Origin en de bekende Host worden gecontroleerd. De portal bewaart
  de sleutel alleen in tabgeheugen. HACS kan na HTTP 401 opnieuw aanmelden,
  met behoud van entiteits-ID's en instellingen.
- Het configuratie-AP gebruikt een privéwachtwoord. Zonder lokaal wachtwoord
  wordt geen open AP gestart. De werkende thuiswifi wordt niet onderbroken
  om de radioverbinding met het herstelnetwerk te testen.
- HTTPS, versleutelde opslag en automatische rollback blijven open punten.
  Zie [beveiliging](security.md) voor activering, herstel en testgrenzen.
