# Ontwikkeling richting Smart Matrix Display 2.0

## Gecontroleerde basis tot en met 1.6.4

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

1. Verplichte [API-authenticatie](security.md) pas activeren nadat de
   eigen HA en overige clients dezelfde sleutel gebruiken. HTTPS en
   versleutelde opslag blijven vervolgwerk.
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

## Beveiligingsfase 1.6.5

De firmware ondersteunt een afzonderlijke API-sleutel, gescheiden beheer,
een gecontroleerde overgang van compatibiliteit naar verplichte toegang en
herstel met de OTA-beheersleutel. Configuratie-import kan deze instelling niet
uitschakelen. Browser-Origin en bekende apparaat-hostnamen worden gecontroleerd
voordat aanvragen wijzigingen uitvoeren. Het herstelnetwerk vereist een
privéwachtwoord; builds zonder dat wachtwoord openen geen onbeveiligd AP.

De portal biedt aanmelding en beveiligingsbeheer, met sleutels uitsluitend in
tabgeheugen. HACS ondersteunt opnieuw aanmelden na HTTP 401 met behoud van de
bestaande config entry en entiteiten, inclusief oudere host-identificaties.
De controles omvatten nu 31 Python-tests,
17 portaltests, vier native testgroepen en de echte heraanmeldflow in een
geïsoleerde HA Core. De bestaande firmware- en hardwarevalidatiebuild blijven
onderdeel van de controle. Zie [beveiliging](security.md) voor de grenzen en
de stapsgewijze activering.

Op 28 december 2026 zijn firmware en portal via OTA bijgewerkt en na elke
herstart gecontroleerd. De zeven opgeslagen layouts en de volledige
displayconfiguratie bleven gelijk aan de privéback-ups. Op het display zijn
verkeerd beheer, vreemde Origin en Host, sleutelverificatie en toegang zonder
sleutel gecontroleerd. De voorbereide sleutel bleef na de portalherstart
geldig. Verplichte authenticatie staat uit. De opslagproef, live sensorproef
en stille MP3-proef slaagden opnieuw, met terugkeer naar de weerklok en
behoud van volume 72. De automatische HACS-installatie in de eigen HA en
de radioverbinding met het herstelnetwerk zijn niet rechtstreeks bevestigd.

## Reparatie layoutopslag 1.6.6

De P2000-layouts liepen tegen de paginabeperking van NVS-strings aan. Gewijzigde
layouts gebruiken nu geverifieerde blobbanken met een slotmap die als laatste
wordt gecommitteerd. De oude stringbanken blijven leesbaar en ongewijzigde
layouts worden niet herschreven. Zie [layoutopslag](layout-storage.md).

De firmware en de twee gevraagde P1/P2-wijzigingen zijn op 30 december 2026
uitgerold. Na een gecontroleerde herstart is de volledige configuratie
vergeleken, met behoud van teksten, dynamische gegevens, de andere vijf
layouts, beveiligingsinstellingen en volume. Alleen de gevraagde achtergrond
en randen verschillen. De nieuwe opslag is permanent bevestigd. Herstarts
wachten op actieve meldingen en audio. Herstel van bloblayouts vereist nu
firmware 1.6.6 of nieuwer. HACS en de bestaande portal zijn hierbij niet
opnieuw geïnstalleerd.
