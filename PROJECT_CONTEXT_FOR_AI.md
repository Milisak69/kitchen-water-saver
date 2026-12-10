# PROJECT_CONTEXT_FOR_AI — Kitchen Water Saver Rev.A

## Purpose
This file is the entry point for any AI or engineer resuming the Kitchen Water Saver project after loss of local context. Read this file first, then `README.md`, the CE technical-file JSON, and the final firmware.

## Authoritative current state — 2026-12-10
- Product: Kitchen Water Saver, Controller Rev.A + Sensor Rev.A.
- MCU: ATmega4808-AU, MegaCoreX, 32-pin standard pinout, UPDI programming.
- Sensor: TOF400C / VL53L1X, I2C address 0x29.
- Valves: 2x Sanela VE-RPE4115NC, 24 V DC, normally closed. Loss of control power closes water.
- Controller/sensor interconnect: USB-C connector used as a proprietary sensor connection. It is NOT USB data. D+/D- carry I2C SDA/SCL.
- Controller PCB and sensor PCB final manufacturing release were electrically cross-checked on 2026-12-10.

## Firmware authority
The current recovered final functional source is:
`firmware/Kitchen_Water_Saver_RevA_v1_9_U7_DOBEH_500_1500_DOSAH_AUTO_25.ino`

Firmware header identifies v1.9 / 2026-12-06. It contains:
- U7 pins 1-2 open: 500 ms water overrun; bridged: 1500 ms.
- U7 pins 2-3 open: automatic empty-sink calibration with bottom minus 10 cm; bridged: fixed detection range 25 cm from sensor.
- EEPROM calibration storage, installation number, 8 cm maximum accepted bottom change, watchdog and sensor power-cycle recovery.
- 120 s maximum AUTO water-flow limit.

### IMPORTANT LED historical comment
Firmware v1.9 contains the historical comment that prototype Rev.A LEDs were mounted with reversed polarity and therefore did not work. That comment describes the OLD prototype only. The FINAL controller PCB release of 2026-12-10 has the LED wiring corrected. The existing active-HIGH LED output code is intended for the corrected PCB. DO NOT 'fix' the final PCB back to the old polarity based on the historical firmware comment.

## Hardware design-source authority
Two independent editable CAD archives are preserved:
1. EasyEDA Professional native project archive:
   `source-archives/easyeda/ProPrj_Kitchen_Faucet_Controller_RevA_2026-12-10.epro2` after reconstruction.
2. Altium editable archive:
   `source-archives/altium/Altium_Kitchen_Faucet_Controller_RevA_2026-12-10.zip` after reconstruction.

The EasyEDA archive contains `Kitchen Faucet Controller RevA.epru` and project assets. The Altium archive contains editable `.SchDoc`, `.PcbDoc` and `.PrjPcb` sources for controller and sensor, including the 9.12.2026 revisions.

## Critical final controller changes made on 2026-12-10
- Controller status LED wiring corrected.
- TUSB320 `VBUS_DET` connected through R19 = 900 kΩ to `USB_VBUS`.
- R19 part selected: CHANGLONG CL0805FN900KPS / JLCPCB C52209984, 0805, 1%.
- U3 (XC6206 3.3 V I2C regulator) VIN moved from permanent +5V_SYS to switched `USB_VBUS`.
- C7 input capacitor moved to `USB_VBUS`; C8 remains on `+3V3_I2C`.
- This makes sensor power-cycling complete and prevents I2C-side parasitic powering when sensor VBUS is off.

## Manufacturing authority
For production, use the FINAL 2026-12-10 Gerber/BOM/PickAndPlace/netlist/schematic set, not older revisions. The CE technical file documents the exact release state and cross-check results.

## CE / compliance status
The technical file is a pre-compliance / self-certification preparation package, not proof that conformity assessment is complete. Before signing an EU Declaration of Conformity, freeze the exact production firmware/hardware configuration and close the required EMC/RoHS evidence and test records.

## Recovery procedure
Binary CAD archives are stored as raw binary Git blobs split into numbered parts. Use `source-archives/reconstruct_sources.py` from a checked-out repository. It concatenates the raw `.bin` parts and verifies SHA-256 against `source-archives/SOURCE_ARCHIVE_MANIFEST.json`.

## Rules for future development
1. Treat files explicitly marked FINAL/current in this archive as authoritative.
2. Do not infer final hardware from old prototype comments or old revisions.
3. Preserve fail-safe behavior: both water valves must be closed with no power.
4. Keep proprietary USB-C sensor port clearly marked NOT USB DATA.
5. After any hardware change regenerate and archive schematic, netlist, Gerber, BOM, Pick&Place and editable CAD source together.
6. After any firmware change archive the exact compiling `.ino`, toolchain/library versions and a concise changelog.
