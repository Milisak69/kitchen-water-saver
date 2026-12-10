# Kitchen Water Saver — Rev.A archive / CE technical file

Archiv projektu vytvořený 10. 12. 2026 jako podklad pro CE samocertifikaci, konfiguraci výroby a dlouhodobou zálohu.

## Stav konfigurace

- Hardware: **Controller Rev.A + Sensor Rev.A**, finální výrobní data 10. 12. 2026.
- Controller: výrobní autorita = finální Gerber + BOM + Pick&Place + netlist + schéma.
- Sensor: výrobní autorita = finální Gerber + BOM + Pick&Place + netlist + schéma + STEP.
- Controller STEP v `binary-backup/controller-prefinal-step/` je pouze **pre-final reference**; vznikl před posledním přesunem C7/C8 a není výrobní autoritou.
- Aktuální firmware: `Kitchen_Water_Saver_RevA_v1_9_U7_DOBEH_500_1500_DOSAH_AUTO_25.ino`, 6. 12. 2026, SHA-256 `e5fd40181894f7341a15198c5280642cf99b9d93bd67b75f5bc7fb893d31cd7a`.
- Historická v1.0 zůstává archivována jako fyzicky ověřená vývojová základna.
- CE stav: **pre-compliance / nepodepsané**. Před finálním EU prohlášením o shodě musí být přesný build v1.9 (nebo formální nástupce) regresně ověřen na finální konfiguraci a musí být doplněny EMC/RoHS důkazy a ostatní otevřené kroky technického spisu.

## Obsah

- `technical-file/` — strukturovaný JSON CE technického spisu; obsahuje i přesný zdroj v1.9.
- `firmware/` — aktuální v1.9 a historická v1.0.
- `source-archives/` — editovatelné CAD zdroje / jejich rekonstruovatelný archiv (EasyEDA Professional a Altium) s vlastním manifestem.
- `binary-backup/release-package/` — Base64 bloky ZIP balíku s Word CE spisem, JSONem, firmwarem a finálními menšími výrobními soubory obou PCB.
- `binary-backup/sensor-step/` — Base64 bloky XZ komprimovaného finálního STEP senzoru.
- `binary-backup/controller-prefinal-step/` — Base64 bloky XZ komprimovaného pre-final STEP kontroléru.
- `reconstruct_backup.py` — rekonstrukce hlavních binárních balíků a kontrola SHA-256.
- `SHA256SUMS.txt` — kontrolní hashe hlavních artefaktů.
- `PROJECT_CONTEXT_FOR_AI.md` — stručný strojově čitelný kontext projektu pro další práci.

## Rekonstrukce binárních záloh

Spusťte z kořene složky `Kitchen-Water-Saver/`:

```bash
python reconstruct_backup.py
```

Skript obnoví release ZIP, finální STEP senzoru a referenční STEP kontroléru a zkontroluje jejich SHA-256.

## Důležité upozornění k proprietárnímu USB-C

USB-C mezi kontrolérem a senzorem **není USB datový port**. Vodiče D+/D- jsou využity jako I2C SDA/SCL. Výrobek a návod musí nést jednoznačné označení typu `SENSOR ONLY / NOT USB DATA`.