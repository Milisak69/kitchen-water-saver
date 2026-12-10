# Kitchen Water Saver — Rev.A archive / CE technical file

Archiv projektu vytvořený 10. 12. 2026 jako podklad pro CE samocertifikaci, řízení konfigurace a obnovu projektu.

## Stav
- Hardware: Controller Rev.A + Sensor Rev.A, výrobní data 10. 12. 2026.
- Controller: finální výrobní autorita = Gerber + BOM + Pick&Place + netlist + schéma z finální sady.
- Sensor: finální výrobní autorita = Gerber + BOM + Pick&Place + netlist + schéma + STEP.
- Controller STEP dostupný při archivaci vznikl před posledním přesunem C7/C8 a je pouze pre-final reference, nikoli výrobní autorita.
- Firmware: přesný zdroj v1.9 z 6. 12. 2026 je aktuální obnovenou funkční autoritou. Starší v1.0 zůstává archivován pouze pro historii.
- CE stav: PRE-COMPLIANCE / NEPODEPSANÉ. Před finálním EU prohlášením o shodě musí být zmrazen výrobní firmware a konfigurace a uzavřeny EMC/RoHS důkazy a testy.

## Obsah GitHub zálohy
- `PROJECT_CONTEXT_FOR_AI.md` — hlavní vstupní dokument pro další AI/vývojáře.
- `technical-file/` — strukturovaný technický spis.
- `firmware/Kitchen_Water_Saver_RevA_v1_9_U7_DOBEH_500_1500_DOSAH_AUTO_25.ino` — aktuální firmware v1.9.
- `firmware/Kitchen_Water_Saver_RevA_v1_0_LAST_PHYSICALLY_VERIFIED.ino` — starší fyzicky ověřená historická verze.
- `source-archives/` — bezeztrátově uložené editovatelné CAD zdroje, rozdělené do binárních částí.
- `source-archives/SOURCE_ARCHIVE_MANIFEST.json` — názvy, velikosti a SHA-256 zdrojových archivů a jednotlivých částí.
- `source-archives/reconstruct_sources.py` — rekonstrukce původních EasyEDA a Altium archivů z částí.
- `SHA256SUMS.txt` — kontrolní součty hlavních archivovaných artefaktů.

## Editovatelné CAD zdroje
Po rekonstrukci vzniknou:
- EasyEDA Professional: `ProPrj_Kitchen Faucet Controller RevA_2026-12-10.epro2`
- Altium: `Altium_Kitchen Faucet Controller RevA_2026-12-10.zip`

Rekonstrukci proveď ze složky `source-archives/` pomocí:
`python reconstruct_sources.py`

Skript spojí části a ověří výsledný SHA-256 podle manifestu.

## Další binární výrobní data
GitHub connector použitý 10. 12. 2026 nepodporoval spolehlivý přenos všech velkých binárních výrobních souborů (např. DOCX, XLSX, ZIP Gerberů a STEP). Tyto soubory proto nejsou bez výslovného ověření vydávány za zazálohované. Kompletní lokální archiv byl vytvořen jako:
`Kitchen_Water_Saver_full_backup_2026-12-10.zip`

## Důležité upozornění
USB-C mezi kontrolérem a senzorem NENÍ standardní USB datový port. D+/D- jsou použity pro I2C SDA/SCL. Výrobek a návod musí být jasně označeny SENSOR ONLY / NOT USB DATA.

## Stav obnovitelnosti po doplnění 10. 12. 2026
Elektronika, firmware a editovatelné CAD zdroje jsou archivovány tak, aby jiná AI nebo vývojář mohl po ztrátě lokálních dat rekonstruovat aktuální stav a pokračovat ve vývoji. Před pokračováním vždy začni souborem `PROJECT_CONTEXT_FOR_AI.md`.
