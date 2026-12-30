# Layoutopslag vanaf firmware 1.6.6

De P2000-layouts konden op firmware 1.6.5 niet worden gewijzigd. De API meldde
een opslagfout terwijl de diagnose nog 213 vrije NVS-entries aangaf. De
basisconfiguratie was al een blob, maar afzonderlijke layouts waren strings.
Voor strings moeten de gebruikte entries binnen één pagina passen. Blobs
kunnen over pagina's worden verdeeld. Zie de
[NVS-documentatie van Espressif](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/storage/nvs_flash.html#structure-of-entry).

## Wijziging

- Bestaande layouts in stringbanken `l`/`b` worden normaal gelezen en blijven
  staan zolang hun inhoud niet verandert. Er is geen volledige herschrijving
  van alle layouts tijdens het opstarten.
- Een gewijzigde of nieuwe layout wordt als blob naar een inactieve bank
  `x`/`y` geschreven. De verificatie leest die kopie volledig terug.
- De nieuwe slotmap wordt daarna als laatste met de basisconfiguratie
  gecommitteerd. Pas dan wordt de vorige layoutkopie verwijderd.
- Een mislukte write of terugleescontrole houdt de vorige configuratie intact.
  De diagnose vermeldt nu ook de foutnaam uit NVS bij een schrijffout.
- Ongeldige slotmappen en onleesbare actieve layouts blokkeren verdere writes.
  De firmware ruimt in die toestand geen mogelijke herstelkopieën op.
- JSON-export, layout-ID's, teksten, dynamische bindings en de overige
  instellingen veranderen niet door het opslagformaat. De diagnose meldt
  `configStorageVersion: 3`.

De firmware blijft afhankelijk van beschikbare NVS-ruimte. Blobs verhelpen
de paginabeperking van strings, maar vergroten de partitie niet.

## Getest vóór de uitrol

De native opslagtest gebruikt de echte ConfigManager en typebewuste NVS-mocks.
Die controleert oude stringopslag, gemengde banken, mislukte layout- en
slotmapwrites, een verkeerde teruggelezen kopie, onderbroken saves,
beschadigde data en herladen in een nieuwe ConfigManager. Stringwrites worden
geweigerd tijdens deze proeven, terwijl blobwrites beschikbaar blijven.

De P1/P2-proef gebruikt ook een privé-kopie van de displayconfiguratie en
vergelijkt de volledige inhoud na wijzigen en herladen. Alleen de gevraagde
achtergrond en rand veranderen. Een grote layout boven de oude stringlimiet
en het verwijderen daarvan worden in de hosttest gecontroleerd.

Een herstartguard controleert op het uitvoeringsmoment opnieuw of een melding
actief is. De test controleert uitstel en het omlopen van de millisecondenteller.

## Herstel

Bewaar vóór de firmware-update de ruwe JSON-configuratie en de twee originele
P2000-layouts buiten Git. Controleer na de firmware-update eerst dat de
configuratie exact gelijk is. Sla daarna de twee gewijzigde layouts via hun
layout-API op. Controleer de volledige configuratie en laad ze na een veilige
herstart opnieuw om de permanente opslag te bevestigen.

Zodra een layout naar een blobbank is geschreven, is firmware 1.6.6 of nieuwer
nodig om deze te lezen. Gebruik de JSON-back-up met deze firmware voor herstel.
Een oudere firmware kan de nieuwe layoutbanken niet lezen. HACS-code en
Home Assistant-instellingen hoeven voor deze opslagwijziging niet te veranderen.

## Controle op het display

Op 30 december 2026 is het geteste firmware-image 1.6.6 via OTA geïnstalleerd
na een nieuwe back-up en controle op meldingen en audio. Na de firmwareboot
kwam de volledige configuratie overeen met de back-up. De twee P2000-layouts
zijn daarna afzonderlijk via hun layout-API aangepast.

Na een extra herstart op een vrij moment kwamen beide layouts met de juiste
instellingen terug uit de permanente opslag: zwart, rand op `(1,1)`, formaat
`126×62`, dikte `2`, P1 rood `#FF0000` en P2 oranje `#FF8C00`. De vergelijking
van de volledige configuratie bevestigde dat alle overige layoutinhoud,
teksten, bindings en instellingen gelijk bleven. De diagnose meldde opslagversie
3 zonder opslagfout, met 211 vrije NVS-entries. API-sleutelverificatie en
toegang voor bestaande clients bleven werken. Volume 72 bleef behouden.

Er is geen testalarmering gestart of actieve melding gewist. De bestaande
webportal en HACS-code zijn voor deze reparatie niet bijgewerkt.
