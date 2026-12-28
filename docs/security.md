# API-beveiliging vanaf 1.6.5

De update behoudt de bestaande clients in compatibiliteitsmodus. Er wordt niet
automatisch een verplichte API-sleutel aangezet. Zonder die verplichting blijft
de gewone API bereikbaar op het vertrouwde LAN. Aanvragen met een vreemde
browser-Origin worden wel geweigerd, ook vóór JSON-verwerking en OTA-writes.
De API accepteert alleen de actuele apparaat-IP, ingestelde hostname of
bijbehorende `.local`-naam als Host. Bij een actief herstelnetwerk kan ook
`192.168.4.1` worden gebruikt. Dit voorkomt dat een willekeurige externe
hostnaam via een gewijzigde DNS-verwijzing dezelfde browser-Origin krijgt.
Een eventuele reverse proxy moet een van deze bekende Host-waarden doorgeven.
De API is HTTP en versleutelt geen verkeer. Gebruik netwerkisolatie en publiceer
de display-API niet rechtstreeks op internet.

## Drie afzonderlijke sleutels

- De OTA-beheersleutel staat privé in `~/SmartMatrix-backups/ota.key`.
  De firmware bevat daarvan alleen de SHA-256-verificatie. Deze sleutel
  beheert OTA en wijzigingen van API-beveiliging.
- De API-sleutel is een afzonderlijke willekeurige waarde van 64 kleine
  hexadecimale tekens. Alleen de verificatiehash wordt in NVS opgeslagen.
  Configuratie-export, layouts en logs bevatten deze sleutel niet.
- Het wachtwoord voor het WPA2-herstelnetwerk staat in
  `~/SmartMatrix-backups/provisioning.key`. `scripts/configure-ota.ps1`
  maakt dit eenmalig aan en gebruikt het opnieuw voor volgende builds.
  De lokale, genegeerde header bevat dit wifiwachtwoord omdat de radio het
  nodig heeft. Neem die header en privésleutels nooit op in Git.

Een build zonder lokaal herstelwachtwoord start geen open configuratie-AP.
Configureer de lokale sleutels vóór de eerste USB-installatie. De normale
thuiswifi-instellingen worden door de update niet gewijzigd. De verbinding
met het beveiligde herstelnetwerk is nog niet fysiek getest; daarvoor zou
de werkende thuiswifi moeten worden onderbroken.

## Gefaseerd verplicht stellen

1. Open **Systeem → API-beveiliging** in de portal. Genereer een API-sleutel
   en sla hem privé op. De portal bewaart hem alleen in het tabgeheugen.
2. Sla de nieuwe sleutel op met de OTA-beheersleutel, terwijl **API-sleutel
   verplicht stellen** nog uit staat. `GET /api/v1/security/verify` vereist
   nu al de nieuwe sleutel, zodat een client hem kan controleren.
3. Configureer dezelfde API-sleutel bij de bestaande HA-integratie via
   **Opnieuw configureren**. Behoud het bestaande device en de entiteiten.
   Werk ook andere API-clients bij. Standaardheader is
   `X-Smart-Matrix-Token`.
4. Stel pas daarna de sleutel verplicht in de portal. De extra bevestiging
   vraagt of de sleutel is bewaard en alle clients zijn bijgewerkt.

Deze uitrol laat de verplichting uit omdat de eigen HA-configuratie niet
rechtstreeks kan worden gecontroleerd. De nieuwe HA-integratie onderscheidt
een ontbrekende/ongeldige sleutel van netwerkuitval. Bij een HTTP 401 vraagt
HA om opnieuw aanmelden. Dat wijzigt alleen de token in dezelfde config entry.

## Beheer en herstel

`GET /api/v1/security` blijft zonder sleutel bereikbaar en geeft alleen de
beveiligingsstatus. Gewone API-routes, inclusief status en configuratie,
vereisen de sleutel zodra de verplichting aan staat. De portalbestanden
blijven publiek zodat het aanmeldformulier bereikbaar blijft.

`PUT /api/v1/security` vereist altijd `X-Smart-Matrix-Admin-Token` met de
OTA-beheersleutel, ook in compatibiliteitsmodus of bij een beschadigde
beveiligingsinstelling. Hiermee kunnen een verloren API-sleutel worden
vervangen en de verplichting worden uitgezet. De OTA-routes blijven hun
bestaande afzonderlijke beheerheader gebruiken. Een API-sleutel geeft geen
toegang tot firmware-updates of beveiligingsbeheer.

De beveiligingsinstelling wordt als één NVS-blob opgeslagen. Een mislukte
schrijfopdracht behoudt de actieve instelling. Ongeldige opslag wordt niet
stil teruggezet naar onbeveiligd. Configuratie-import en display-reset
schakelen authenticatie niet uit. De OTA-uploader kan de API-sleutel lezen
uit `~/SmartMatrix-backups/api.key`, of een afwijkend `-ApiKeyPath`.

Er is nog geen HTTPS op het display, NVS-encryptie, individueel ingetrokken
clientsleutels of automatische rollback. Firmware ouder dan 1.6.5 handhaaft
de nieuwe API-authenticatie niet. Gebruik geen downgrade als herstel voor
een vergeten sleutel; gebruik de afzonderlijke beheersleutel.

## Controles

De native tests controleren verplichte en optionele toegang, onbekende routes,
browser-Origin, gescheiden beheer, sleutelrotatie, beschadigde opslag,
mislukte writes en herstel na opnieuw opstarten. Portaltests controleren
sleutelverificatie, de headergrenzen, afmelden en een geweigerde login.
Een geïsoleerde HA Core doorloopt de echte heraanmeldflow, inclusief een
verkeerde token en behoud van entiteits-ID's. `tests/device_security.py`
controleert op het gekozen display de guards en een voorbereide sleutel,
zonder verplichte toegang te activeren of wifi te onderbreken.
