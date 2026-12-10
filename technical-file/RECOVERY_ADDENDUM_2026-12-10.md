# Recovery addendum — 2026-12-10

Tento addendum aktualizuje pouze stav dostupnosti zdrojových podkladů po vytvoření původního CE technical-file snapshotu.

## Nově obnovené podklady
- Přesný firmware: `Kitchen_Water_Saver_RevA_v1_9_U7_DOBEH_500_1500_DOSAH_AUTO_25.ino`, hlavička v1.9 / 2026-12-06.
- Nativní EasyEDA Professional projekt: `ProPrj_Kitchen Faucet Controller RevA_2026-12-10.epro2`.
- Nezávislý Altium archiv: `Altium_Kitchen Faucet Controller RevA_2026-12-10.zip`.

Původní Word/JSON technický spis byl vytvořen před tímto následným dohledáním souborů, proto jeho tvrzení o nedostupnosti původního zdroje v1.9 představuje historický stav v okamžiku vytvoření dokumentu, nikoli aktuální stav archivu.

## Autorita pro pokračování vývoje
Pro firmware je aktuální obnovenou autoritou v1.9 uložená v `firmware/`.
Pro editovatelný hardware jsou autoritativní obnovené CAD archivy v `source-archives/`, rekonstruovatelné pomocí `source-archives/reconstruct_sources.py`.
Pro orientaci nové AI je nadřazený vstupní dokument `PROJECT_CONTEXT_FOR_AI.md`.

## Poznámka k LED
Komentář ve firmware v1.9 o obrácené polaritě LED popisuje starší prototyp. Finální Controller PCB Rev.A z 2026-12-10 má zapojení LED opraveno; aktivní-HIGH řízení ve firmware je určeno pro opravenou PCB.
