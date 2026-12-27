# Software RC testen

Lokale checks:

```powershell
npm install
npm run portal:lint
npm run portal:typecheck
npm run portal:test
npm run portal:build
python -m platformio run -d firmware
python -m ruff check custom_components
python -m compileall -q custom_components
```

De pure Vitest-suite test layoutvalidatie, klokmigratie, variable fallback, P2000 rules, queue-limieten en het interruption/resume-scenario.

De browser-flow is handmatig testbaar via:

1. `npm run dev`;
2. **Layouts** openen en een layout previewen/importeren/exporteren;
3. **Builder** openen en een element toevoegen, slepen, resizen, dupliceren, verwijderen en opslaan;
4. **Events / P2000** openen;
5. HA-bericht, P2000 preset en burst uitvoeren;
6. history en queue-resultaten controleren.

Deterministische golden-frame tests en een versnelde 24-uurs soak test zijn voorbereid als volgende testfase; fysieke frame-uitvoer blijft hardwareafhankelijk.

## Integratie, audio en Assist

Gebruik een aparte Python 3.14-omgeving voor de HA Core-tests. Installeer
`tests/requirements.txt` en voer daarna de volgende controles uit.

```powershell
python -m unittest discover -s tests -v
python tests/ha_smoke.py
python tests/assist_blueprint.py
python -m ruff check custom_components tests
```

De audiotests gebruiken stille fixtures. `tests/device_audio.py` controleert
optioneel de echte mediaspeler en decoder met een expliciet opgegeven host en
apparaat-ID. Het script start een aparte HA-testinstantie en controleert vóór en
na de overdracht de configuratie, het volume en de klok. Het verandert geen
HA-automatiseringen. De TTS-provider wordt in die test gesimuleerd.

`tests/device_sensors.py` test doorlopende sensorupdates met een opgegeven
bestaande layout en een tijdelijke weergave van de configuratie in de
HA-testinstantie. De displayconfiguratie wordt daarbij niet geschreven.
`tests/device_storage.py` controleert afzonderlijk toevoegen, vervangen en
verwijderen van uitsluitend een uniek benoemde testlayout. Beide scripts
controleren achteraf de oorspronkelijke configuratie.
