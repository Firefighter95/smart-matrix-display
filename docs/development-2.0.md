# Ontwikkeling richting Smart Matrix Display 2.0

## Gecontroleerd in 1.6.4

De ontwikkelpatch is toegepast op de bestaande repository. De bestaande
HA-domeinnaam en unieke ID's zijn behouden. Opgeslagen layouts, de weerklok,
P2000-layouts en de configuratie zijn na updates met de lokale back-ups vergeleken.

- Vaste meldingslayouts kunnen als afzonderlijke HA-schakelaars verschijnen.
  De builder bepaalt de duur, prioriteit en zichtbaarheid in HA. Duur nul
  houdt de melding vast tot uitschakelen.
- Dynamische tekst werkt via de standaard notify-entiteit. De oude acties
  blijven beschikbaar voor uitgebreidere berichten en P2000.
- De wachtrij ondersteunt onderbreken, resterende duur, hervatten, TTL,
  annuleren, vasthouden en begrensde historie zonder berichtinhoud.
- Toegestane sensoren kunnen tijdens een actieve of wachtende layout worden
  ververst. De wijziging verlengt de melding niet.
- De builder biedt pictogrammen, knipperen, lagen, een lichtkrant en een
  tijdelijke preview zonder opslaan.
- Korte MP3/WAV-aankondigingen worden op de HA-server omgezet. De Nederlandse
  Assist-blueprint stuurt tekst via de bestaande spraakassistent naar notify.
- OTA controleert de lokale sleutel en het geteste image. Elke upload krijgt
  een privéback-up en controles na de herstart.
- De basisconfiguratie gebruikt binaire NVS-opslag om versnipperde vrije ruimte
  te kunnen benutten. Layouts gebruiken een inactief slot en de nieuwe slotmap
  wordt als laatste opgeslagen. Grote configuratiebomen gebruiken PSRAM.

## Uitgevoerde controles

De lokale en GitHub-controles omvatten 26 Python-tests, 11 portaltests,
HA Core met service-aanroepen, de Nederlandse Assist-zinnen, C++-tests voor de
wachtrij, opslag en geheugentoewijzing, plus de normale firmware- en
hardwarevalidatiebuild. De normale portal en de ESP32-portal zijn gebouwd.

Op het display zijn onderbreken en hervatten, een P2000-testmelding,
handmatig uitschakelen, automatisch uitschakelen en terugkeer naar de weerklok
gecontroleerd. De sensorroute is getest vanuit een aparte HA-instantie.
Toevoegen en vervangen van een uniek benoemde testlayout zijn gecontroleerd.
De testlayout is verwijderd en de configuratie kwam overeen met de
beginsituatie. Een stil MP3-fragment doorliep de echte mediaspeleractie,
conversie en decoder met behoud van het volume.

De TTS-provider was in die test gesimuleerd. Verstaanbaarheid en de eigen
HA-provider zijn nog te bevestigen. Er was geen directe toegang tot de eigen
HA-server voor controle van de automatische HACS-installatie en de entiteiten.

## Resterende fasen

1. Volledige API-authenticatie en beveiligde provisioning uitwerken met
   behoud van bestaande clients. De huidige API gebruikt een vertrouwd LAN.
2. Gecontroleerd herstel en automatische OTA-rollback onderzoeken. Een echte
   stroomonderbreking tijdens flashwrites is nog niet op hardware getest.
3. De regel- en profieluitvoering op de firmware gelijkmaken aan de simulator.
4. Uitgebreide fonts, meer pictogrammen en volledige rendererpariteit toevoegen.
5. Native Assist-satellite, microfoontransport, echo-onderdrukking en wake word
   bouwen en afstemmen op een bereikbare eigen Assist-pipeline.
6. Duurtesten en fysieke beeld- en spraakcontrole uitvoeren voor de 2.0-release.

De [Assist-blueprint](../blueprints/automation/smart_matrix_display/assist.yaml)
moet apart als automatisering worden toegevoegd. Zie [OTA en herstel](ota.md)
voor het nieuwe opslagformaat. Na de migratie vereist herstel firmware 1.6.4
of nieuwer. De JSON-back-up blijft bruikbaar.
