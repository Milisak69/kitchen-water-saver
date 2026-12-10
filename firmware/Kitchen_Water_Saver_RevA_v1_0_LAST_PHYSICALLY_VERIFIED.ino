/*
  KITCHEN WATER SAVER - Controller Rev.A
  Firmware v1.0 / 2026-11-10

  Hardware:
    - ATmega4808-AU, pouzdro TQFP32 (MegaCoreX: 32 pin standard)
    - TOF400C / VL53L1X, I2C, adresa 0x29
    - 2x ventil Sanela VE-RPE4115NC, 24 V DC, NC
    - ovladace MOSFET Q1/Q2, zelena LED, cervena LED
    - volitelny externi prepinac ON/AUTO/OFF (2 vstupy active LOW)

  Arduino IDE:
    1) Spravce desek: MegaCoreX (MCUdude)
       https://mcudude.github.io/MegaCoreX/package_MCUdude_MegaCoreX_index.json
    2) Vybrat ATmega4808, pinout "32 pin standard", nahrat pres UPDI.
    3) Spravce knihoven: VL53L1X by Pololu.

  DULEZITE: konektor USB-C mezi kontrolerem a senzorem neni standardni
  USB datovy port. Nepripojujte do nej PC ani bezne USB periferie.

  Toto je prvni prototypova verze. Pred napojenim na vodu otestujte vystupy,
  polarity a cele chovani s odpojenymi ventily / bez tlaku vody.
*/

#include <Arduino.h>
#include <Wire.h>
#include <VL53L1X.h>
#include <avr/wdt.h>

#if !defined(MEGACOREX) || !defined(MEGACOREX_DEFAULT_32PIN_PINOUT)
  #error "Vyberte MegaCoreX / ATmega4808 / 32 pin standard."
#endif

// ============================================================================
// UZIVATELSKE NASTAVENI - ZDE MUZETE VZDALENOSTI KDYKOLI ZMENIT
// ============================================================================
constexpr uint16_t DETEKCE_OD_MM      = 70;      // 7 cm; napr. 100 = 10 cm
constexpr uint16_t DETEKCE_DO_MM      = 300;     // 30 cm; napr. 250 = 25 cm

constexpr uint16_t POTVRZENI_MS       = 80;      // potvrzeni pritomnosti
constexpr uint16_t DOBEH_VODY_MS      = 700;     // dobeh po ztrate objektu
constexpr uint32_t MAX_PRUTOK_MS      = 120000UL; // 120 s, pouze v AUTO

// Senzor meri v intervalu 50 ms. Rozsah "Short" pro 7-30 cm vyhovuje.
constexpr uint16_t PERIODA_MERENI_MS = 50;
constexpr uint32_t TIMING_BUDGET_US   = 30000UL;
constexpr uint8_t  ROI_SIRKA          = 16;      // 16 = plne zorne pole
constexpr uint8_t  ROI_VYSKA          = 16;      // lze zmensit napr. na 8

constexpr uint16_t CEKANI_NA_NAPAJENI_MS = 150;
constexpr uint16_t MAX_BEZ_DAT_MS        = 500;
constexpr uint16_t NOVY_POKUS_MS        = 2000;
constexpr uint16_t ODRUSENI_PREPINACE_MS = 30;

static_assert(DETEKCE_OD_MM < DETEKCE_DO_MM, "Neplatny interval detekce.");
static_assert(ROI_SIRKA >= 4 && ROI_SIRKA <= 16, "ROI sirka musi byt 4 az 16.");
static_assert(ROI_VYSKA >= 4 && ROI_VYSKA <= 16, "ROI vyska musi byt 4 az 16.");

// ============================================================================
// ZAPOJENI PODLE CONTROLLER REVA, 2026-11-09
// ============================================================================
constexpr uint8_t PIN_VENTIL_TEPLA     = PIN_PC0; // HIGH = NC ventil otevre
constexpr uint8_t PIN_VENTIL_STUDENA   = PIN_PC1; // HIGH = NC ventil otevre
constexpr uint8_t PIN_REZIM_ON_N       = PIN_PC2; // LOW = ON
constexpr uint8_t PIN_REZIM_OFF_N      = PIN_PC3; // LOW = OFF
constexpr uint8_t PIN_LED_ZELENA      = PIN_PD0;
constexpr uint8_t PIN_LED_CERVENA     = PIN_PD1;
constexpr uint8_t PIN_USB_ATTACH_N    = PIN_PD2; // LOW = senzor USB-C pripojen
constexpr uint8_t PIN_SENSOR_PWR_EN_N = PIN_PD3; // LOW = 5V senzor zapnut

// I2C: SDA=PA2, SCL=PA3, hardwarove piny Wire v MegaCoreX.

enum class Rezim : uint8_t { AUTO, ON, OFF };
enum class SenzorStav : uint8_t { ODPOJEN, CEKANI_NA_START, BEZI, CEKANI_NA_RETRY };

VL53L1X senzor;

Rezim rezim = Rezim::AUTO;
Rezim kandidatRezimu = Rezim::AUTO;
uint32_t rezimOdMs = 0;

bool usbPripojen = false;
bool usbKandidat = false;
uint32_t usbZmenaMs = 0;

SenzorStav stavSenzoru = SenzorStav::ODPOJEN;
uint32_t stavSenzoruOdMs = 0;
uint32_t posledniDataMs = 0;
bool senzorPripraven = false;

bool objektKandidat = false;
uint32_t objektOdMs = 0;
bool potvrzenyObjekt = false;
uint32_t naposledyObjektMs = 0;

bool prazdnaZona = false;
uint32_t prazdnaZonaOdMs = 0;
bool blokaceLimitem = false;

bool ventilyOtevrene = false;
uint32_t otevrenoOdMs = 0;

void nastavVentily(bool otevrit)
{
  // Dva NC ventily: bez proudu ZAVRENO, na 24 V OTEVRENO.
  digitalWrite(PIN_VENTIL_TEPLA, otevrit ? HIGH : LOW);
  digitalWrite(PIN_VENTIL_STUDENA, otevrit ? HIGH : LOW);
  ventilyOtevrene = otevrit;
  if (otevrit) otevrenoOdMs = millis();
}

void napajeniSenzoru(bool zapnout)
{
  // AP21410FM-7 ma active-LOW EN.
  digitalWrite(PIN_SENSOR_PWR_EN_N, zapnout ? LOW : HIGH);
}

Rezim ctiRezim()
{
  const bool on  = digitalRead(PIN_REZIM_ON_N)  == LOW;
  const bool off = digitalRead(PIN_REZIM_OFF_N) == LOW;

  // Obe LOW = neplatna kombinace, prednost ma bezpecne OFF.
  if (off) return Rezim::OFF;
  if (on)  return Rezim::ON;
  return Rezim::AUTO; // oba vstupy HIGH i bez osazeneho prepinace
}

void aktualizujRezim(uint32_t ted)
{
  const Rezim novy = ctiRezim();
  if (novy != kandidatRezimu)
  {
    kandidatRezimu = novy;
    rezimOdMs = ted;
  }
  if (kandidatRezimu != rezim && ted - rezimOdMs >= ODRUSENI_PREPINACE_MS)
  {
    rezim = kandidatRezimu;
    // Vstup do AUTO vzdy vyzaduje nove potvrzeni objektu.
    if (rezim == Rezim::AUTO)
    {
      potvrzenyObjekt = false;
      objektKandidat = false;
    }
  }
}

void aktualizujPripojeni(uint32_t ted)
{
  const bool nove = (digitalRead(PIN_USB_ATTACH_N) == LOW);
  if (nove != usbKandidat)
  {
    usbKandidat = nove;
    usbZmenaMs = ted;
  }
  if (usbKandidat != usbPripojen && ted - usbZmenaMs >= ODRUSENI_PREPINACE_MS)
  {
    usbPripojen = usbKandidat;
  }
}

void zrusDetekci()
{
  objektKandidat = false;
  potvrzenyObjekt = false;
  prazdnaZona = false;
}

void restartSenzoruPozdeji(uint32_t ted)
{
  senzorPripraven = false;
  zrusDetekci();
  napajeniSenzoru(false);
  stavSenzoru = SenzorStav::CEKANI_NA_RETRY;
  stavSenzoruOdMs = ted;
}

bool inicializujSenzor()
{
  senzor.setTimeout(250);  // I2C inicializace se nesmi zacyklit natrvalo

  // 0x29 je vychozi I2C adresa VL53L1X.
  Wire.beginTransmission(0x29);
  if (Wire.endTransmission() != 0) return false;
  if (!senzor.init()) return false;
  if (!senzor.setDistanceMode(VL53L1X::Short)) return false;
  if (!senzor.setMeasurementTimingBudget(TIMING_BUDGET_US)) return false;

  senzor.setROISize(ROI_SIRKA, ROI_VYSKA);
  senzor.startContinuous(PERIODA_MERENI_MS);
  return senzor.last_status == 0;
}

void zpracujVzdalenost(uint16_t mm, bool platne, uint32_t ted)
{
  const bool vZone = platne && mm >= DETEKCE_OD_MM && mm <= DETEKCE_DO_MM;

  if (vZone)
  {
    prazdnaZona = false;
    if (!objektKandidat)
    {
      objektKandidat = true;
      objektOdMs = ted;
    }
    if (ted - objektOdMs >= POTVRZENI_MS)
    {
      potvrzenyObjekt = true;
      naposledyObjektMs = ted;
    }
  }
  else
  {
    objektKandidat = false;
    if (!prazdnaZona)
    {
      prazdnaZona = true;
      prazdnaZonaOdMs = ted;
    }
    // Po prekroceni limitu je nutne objekt na chvili opravdu oddalit.
    if (blokaceLimitem && ted - prazdnaZonaOdMs >= DOBEH_VODY_MS)
    {
      blokaceLimitem = false;
      potvrzenyObjekt = false;
    }
  }
}

void aktualizujSenzor(uint32_t ted)
{
  if (!usbPripojen)
  {
    if (stavSenzoru != SenzorStav::ODPOJEN)
    {
      napajeniSenzoru(false);
      stavSenzoru = SenzorStav::ODPOJEN;
      senzorPripraven = false;
      zrusDetekci();
    }
    return;
  }

  switch (stavSenzoru)
  {
    case SenzorStav::ODPOJEN:
      napajeniSenzoru(true);
      stavSenzoruOdMs = ted;
      stavSenzoru = SenzorStav::CEKANI_NA_START;
      break;

    case SenzorStav::CEKANI_NA_START:
      if (ted - stavSenzoruOdMs >= CEKANI_NA_NAPAJENI_MS)
      {
        if (inicializujSenzor())
        {
          senzorPripraven = true;
          posledniDataMs = ted;
          zrusDetekci();
          stavSenzoru = SenzorStav::BEZI;
        }
        else restartSenzoruPozdeji(ted);
      }
      break;

    case SenzorStav::BEZI:
      if (senzor.dataReady())
      {
        const uint16_t mm = senzor.read(false); // neblokujici cteni
        if (senzor.last_status != 0 || senzor.timeoutOccurred())
        {
          restartSenzoruPozdeji(ted);
          break;
        }
        posledniDataMs = ted;
        const bool platne = (senzor.ranging_data.range_status == VL53L1X::RangeValid);
        zpracujVzdalenost(mm, platne, ted);
      }
      if (ted - posledniDataMs > MAX_BEZ_DAT_MS)
      {
        restartSenzoruPozdeji(ted);
      }
      break;

    case SenzorStav::CEKANI_NA_RETRY:
      if (ted - stavSenzoruOdMs >= NOVY_POKUS_MS)
      {
        napajeniSenzoru(true);
        stavSenzoruOdMs = ted;
        stavSenzoru = SenzorStav::CEKANI_NA_START;
      }
      break;
  }
}

void aktualizujVentily(uint32_t ted)
{
  bool otevrit = false;

  switch (rezim)
  {
    case Rezim::OFF:
      otevrit = false;
      break;

    case Rezim::ON:
      otevrit = true; // rucni rezim funguje i pri chybe senzoru
      break;

    case Rezim::AUTO:
      otevrit = senzorPripraven && !blokaceLimitem && potvrzenyObjekt &&
                (ted - naposledyObjektMs <= DOBEH_VODY_MS);
      if (otevrit && ventilyOtevrene && ted - otevrenoOdMs >= MAX_PRUTOK_MS)
      {
        blokaceLimitem = true;
        otevrit = false;
      }
      break;
  }

  if (otevrit != ventilyOtevrene) nastavVentily(otevrit);
}

void aktualizujLed(uint32_t ted)
{
  bool zelena = false;
  bool cervena = false;

  if (rezim == Rezim::OFF)
  {
    cervena = true;
  }
  else if (rezim == Rezim::ON)
  {
    zelena = true;
  }
  else if (blokaceLimitem)
  {
    cervena = (ted / 125UL) % 2U == 0U; // rychle blikani
  }
  else if (!senzorPripraven)
  {
    cervena = (ted / 500UL) % 2U == 0U; // chyba/odpojeno
  }
  else if (ventilyOtevrene)
  {
    zelena = (ted / 500UL) % 2U == 0U; // voda tece
  }
  else
  {
    zelena = true; // AUTO pripraveno
  }

  digitalWrite(PIN_LED_ZELENA, zelena ? HIGH : LOW);
  digitalWrite(PIN_LED_CERVENA, cervena ? HIGH : LOW);
}

void setup()
{
  // Bezpecny startup: nejdriv nastavit vystupy LOW, pak jejich smer.
  digitalWrite(PIN_VENTIL_TEPLA, LOW);
  digitalWrite(PIN_VENTIL_STUDENA, LOW);
  pinMode(PIN_VENTIL_TEPLA, OUTPUT);
  pinMode(PIN_VENTIL_STUDENA, OUTPUT);

  digitalWrite(PIN_SENSOR_PWR_EN_N, HIGH); // active LOW, tedy vypnuto
  pinMode(PIN_SENSOR_PWR_EN_N, OUTPUT);

  digitalWrite(PIN_LED_ZELENA, LOW);
  digitalWrite(PIN_LED_CERVENA, LOW);
  pinMode(PIN_LED_ZELENA, OUTPUT);
  pinMode(PIN_LED_CERVENA, OUTPUT);

  pinMode(PIN_REZIM_ON_N, INPUT_PULLUP);
  pinMode(PIN_REZIM_OFF_N, INPUT_PULLUP);
  pinMode(PIN_USB_ATTACH_N, INPUT_PULLUP);

  Wire.begin();
  Wire.setClock(100000); // spolehlivejsi pro kabel mezi obema PCB

  // Watchdog chrani pred zablokovanim programu / I2C (cca 4 sekundy).
  // Starsi avr-libc v Arduino AVR GCC 7.3 nema symbol WDTO_4S pro megaAVR-0.
  // Nastaveni registru je primo podporovane ATmega4808 a MegaCoreX.
  while (WDT.STATUS & WDT_SYNCBUSY_bm) { }
  _PROTECTED_WRITE(WDT.CTRLA, WDT_PERIOD_4KCLK_gc);
}

void loop()
{
  wdt_reset();
  const uint32_t ted = millis();

  aktualizujRezim(ted);
  aktualizujPripojeni(ted);
  aktualizujSenzor(ted);
  aktualizujVentily(ted);
  aktualizujLed(ted);
}