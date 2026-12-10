/*
  KITCHEN WATER SAVER - Controller Rev.A
  Firmware v1.9 / 2026-12-06

  Hardware:
    - ATmega4808-AU, pouzdro TQFP32 (MegaCoreX: 32 pin standard)
    - TOF400C / VL53L1X, I2C, adresa 0x29
    - 2x ventil Sanela VE-RPE4115NC, 24 V DC, NC
    - ovladace MOSFET Q1/Q2, zelena LED, cervena LED
    - U7, dva nezavisle vstupy proti spolecnemu pinu 2 (GND):
      * pin 1-2 rozpojen: dobeh 500 ms; propojen: dobeh 1500 ms
      * pin 2-3 rozpojen: automaticka kalibrace dna - 10 cm
      * pin 2-3 propojen: pevny dosah 25 cm od senzoru
      * obe dvojice mohou byt propojene soucasne: 25 cm + 1500 ms
    - v pevnem rezimu se NEmeni EEPROM ani se nevyzaduje kalibrace
    - v automatickem rezimu: kalibrace prazdneho drezu po zapnuti,
      zaloha v EEPROM (pripadny rozdil pres 8 cm odmitne nove mereni)
    - pro prvni kalibraci MUSI byt drez prazdny; klidny hrnec nejde
      opticky rozeznat od dna drezu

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
#include <EEPROM.h>
#include <avr/wdt.h>

#if !defined(MEGACOREX) || !defined(MEGACOREX_DEFAULT_32PIN_PINOUT)
  #error "Vyberte MegaCoreX / ATmega4808 / 32 pin standard."
#endif

// ============================================================================
// UZIVATELSKE NASTAVENI
// ============================================================================
constexpr uint16_t DETEKCE_OD_MM          = 70;       // min. vzdalenost 7 cm
constexpr uint16_t ODSTUP_OD_DNA_MM      = 100;      // kalibrace: dno minus 10 cm
constexpr uint16_t PEVNY_DOSAH_MM        = 250;      // propojeni U7/2-3: dosah do 25 cm

// Pri prestehovani senzoru na jinou vysku zvyste CISLO_INSTALACE na 2, 3...
// Tim se ignoruje ulozena kalibrace a provede se nova (prazdny drez!).
constexpr uint8_t  CISLO_INSTALACE       = 1;

constexpr uint16_t POTVRZENI_MS           = 80;
constexpr uint16_t DOBEH_KRATKY_MS        = 500;      // rozpojene U7/1-2
constexpr uint16_t DOBEH_DLOUHY_MS        = 1500;     // propojene U7/1-2
constexpr uint16_t RESET_BLOKACE_MS       = 700;
constexpr uint32_t MAX_PRUTOK_MS          = 120000UL; // 120 s, jen AUTO

// Kalibrace: 20 po sobe jdoucich platnych mereni s malym rozptylem.
constexpr uint8_t  KAL_POCET_MERENI       = 20;
constexpr uint16_t KAL_MAX_ROZPTYL_MM     = 50;       // max-min jednotlivych mereni
constexpr uint16_t KAL_MAX_ZMENA_MM       = 80;       // ochrana ulozene hodnoty
constexpr uint16_t KAL_MIN_DNO_MM         = 300;      // 30 cm
constexpr uint16_t KAL_MAX_DNO_MM         = 1600;     // 160 cm
constexpr uint32_t KAL_TIMEOUT_MS         = 7000UL;
constexpr uint32_t KAL_RETRY_MS           = 3000UL;   // pokud zadna platna kalibrace
constexpr uint16_t EEPROM_MIN_ZMENA_MM    = 10;       // omezeni zapisu EEPROM

// Rezimu Long dovoluje zmerit i vzdaleny drez.
constexpr uint16_t PERIODA_MERENI_MS      = 70;
constexpr uint32_t TIMING_BUDGET_US       = 50000UL;
constexpr uint8_t  ROI_SIRKA              = 16;
constexpr uint8_t  ROI_VYSKA              = 16;

constexpr uint16_t CEKANI_NA_NAPAJENI_MS  = 150;
constexpr uint16_t MAX_BEZ_DAT_MS         = 500;
constexpr uint16_t NOVY_POKUS_MS          = 2000;
constexpr uint16_t ODRUSENI_PREPINACE_MS  = 30;

static_assert(KAL_MIN_DNO_MM > DETEKCE_OD_MM + ODSTUP_OD_DNA_MM,
              "Minimum dna musi presahovat zvolenou detekcni zonu.");
static_assert(KAL_MIN_DNO_MM < KAL_MAX_DNO_MM, "Neplatne meze kalibrace.");
static_assert(KAL_POCET_MERENI > 2, "Prilis malo kalibracnich mereni.");
static_assert(ROI_SIRKA >= 4 && ROI_SIRKA <= 16, "ROI sirka 4 az 16.");
static_assert(ROI_VYSKA >= 4 && ROI_VYSKA <= 16, "ROI vyska 4 az 16.");

// ============================================================================
// ZAPOJENI PODLE CONTROLLER REVA, 2026-11-09
// ============================================================================
constexpr uint8_t PIN_VENTIL_TEPLA     = PIN_PC0; // HIGH = NC ventil otevre
constexpr uint8_t PIN_VENTIL_STUDENA   = PIN_PC1; // HIGH = NC ventil otevre
constexpr uint8_t PIN_DOBEH_1500_N      = PIN_PC2; // U7/1-2 spojeno (LOW) = 1500 ms
constexpr uint8_t PIN_DOSAH_25_N        = PIN_PC3; // U7/2-3 spojeno (LOW) = 25 cm
constexpr uint8_t PIN_LED_ZELENA      = PIN_PD0;
constexpr uint8_t PIN_LED_CERVENA     = PIN_PD1;
constexpr uint8_t PIN_USB_ATTACH_N    = PIN_PD2; // LOW = senzor USB-C pripojen
constexpr uint8_t PIN_SENSOR_PWR_EN_N = PIN_PD3; // LOW = 5V senzor zapnut

// I2C: SDA=PA2, SCL=PA3, hardwarove piny Wire v MegaCoreX.

enum class Rezim : uint8_t { KAL_500, KAL_1500, PEVNY_25_500, PEVNY_25_1500 };
enum class SenzorStav : uint8_t { ODPOJEN, CEKANI_NA_START, BEZI, CEKANI_NA_RETRY };

VL53L1X senzor;

Rezim rezim = Rezim::KAL_500;
Rezim kandidatRezimu = Rezim::KAL_500;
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
bool objektPraveVZone = false;  // ponechano pro pripadne ladeni
uint32_t naposledyObjektMs = 0;

bool prazdnaZona = false;
uint32_t prazdnaZonaOdMs = 0;
bool blokaceLimitem = false;

bool ventilyOtevrene = false;
uint32_t otevrenoOdMs = 0;

// Ulozena kalibrace. Komplement chrani pred nahodnymi bajty v EEPROM.
struct KalibraceZaznam {
  uint16_t magic;
  uint8_t  instalace;
  uint16_t dnoMm;
  uint16_t kontrola;
};
constexpr uint16_t KAL_MAGIC = 0xC6E2;

bool existujeUlozeneDno = false;
uint16_t ulozeneDnoMm = 0;
uint16_t aktualniDnoMm = 0;
bool kalibracePlatna = false;
bool kalibraceDokoncena = false;
bool kalibraceProbiha = false;
uint32_t kalibraceOdMs = 0;
uint32_t posledniNeuspechKalMs = 0;
uint8_t kalPocet = 0;
uint32_t kalSoucet = 0;
uint16_t kalMin = 0;
uint16_t kalMax = 0;

bool pouzivaKalibraci()
{
  return rezim == Rezim::KAL_500 || rezim == Rezim::KAL_1500;
}

uint16_t vybranyDobehMs()
{
  return (rezim == Rezim::KAL_1500 || rezim == Rezim::PEVNY_25_1500)
         ? DOBEH_DLOUHY_MS : DOBEH_KRATKY_MS;
}

uint16_t rozdilMm(uint16_t a, uint16_t b)
{
  return a > b ? a - b : b - a;
}

void nactiUlozeneDno()
{
  KalibraceZaznam z;
  EEPROM.get(0, z);
  existujeUlozeneDno =
      (z.magic == KAL_MAGIC &&
       z.instalace == CISLO_INSTALACE &&
       z.dnoMm >= KAL_MIN_DNO_MM && z.dnoMm <= KAL_MAX_DNO_MM &&
       z.kontrola == static_cast<uint16_t>(~z.dnoMm));
  if (existujeUlozeneDno) ulozeneDnoMm = z.dnoMm;
}

void ulozDno(uint16_t dnoMm)
{
  if (existujeUlozeneDno && rozdilMm(ulozeneDnoMm, dnoMm) < EEPROM_MIN_ZMENA_MM)
    return;

  const KalibraceZaznam z = {
    KAL_MAGIC, CISLO_INSTALACE, dnoMm, static_cast<uint16_t>(~dnoMm)
  };
  EEPROM.put(0, z); // EEPROM.put pouziva update (beze zmeny neprepisuje)
  ulozeneDnoMm = dnoMm;
  existujeUlozeneDno = true;
}

void vynulujVzorkyKalibrace()
{
  kalPocet = 0;
  kalSoucet = 0;
  kalMin = 0;
  kalMax = 0;
}

void zacniKalibraci(uint32_t ted)
{
  kalibraceProbiha = true;
  kalibraceDokoncena = false;
  kalibracePlatna = false; // AUTO nema vodu, dokud kalibrace neskonci
  kalibraceOdMs = ted;
  vynulujVzorkyKalibrace();
  potvrzenyObjekt = false;
  objektKandidat = false;
  objektPraveVZone = false;
}

void dokonciKalibraci(uint16_t namereneDnoMm)
{
  // 0 = neuspech, nebo nepripustna zmena oproti EEPROM.
  uint16_t vybraneDnoMm = 0;
  if (namereneDnoMm >= KAL_MIN_DNO_MM && namereneDnoMm <= KAL_MAX_DNO_MM)
  {
    if (!existujeUlozeneDno ||
        rozdilMm(namereneDnoMm, ulozeneDnoMm) <= KAL_MAX_ZMENA_MM)
    {
      vybraneDnoMm = namereneDnoMm;
      ulozDno(vybraneDnoMm);
    }
  }
  if (!vybraneDnoMm && existujeUlozeneDno)
    vybraneDnoMm = ulozeneDnoMm; // pri obsazenem drezu ponech ulozeny stav

  kalibraceProbiha = false;
  kalibracePlatna = (vybraneDnoMm != 0);
  kalibraceDokoncena = kalibracePlatna;
  aktualniDnoMm = vybraneDnoMm;
  // Kdyz neni ani zaloha, zkousej kalibrovat znovu po dalsim intervalu.
  posledniNeuspechKalMs = millis();
  potvrzenyObjekt = false;
  objektKandidat = false;
  objektPraveVZone = false;
}

void pridejKalibracniVzorek(uint16_t mm, bool platne)
{
  if (!kalibraceProbiha) return;
  if (!platne || mm < KAL_MIN_DNO_MM || mm > KAL_MAX_DNO_MM)
  {
    vynulujVzorkyKalibrace();
    return;
  }

  if (kalPocet == 0)
  {
    kalMin = mm;
    kalMax = mm;
    kalSoucet = mm;
    kalPocet = 1;
  }
  else
  {
    const uint16_t novyMin = mm < kalMin ? mm : kalMin;
    const uint16_t novyMax = mm > kalMax ? mm : kalMax;
    if (novyMax - novyMin > KAL_MAX_ROZPTYL_MM)
    {
      // Objekt se pohnul; hledej novou souvislou sadu mereni.
      kalMin = mm;
      kalMax = mm;
      kalSoucet = mm;
      kalPocet = 1;
    }
    else
    {
      kalMin = novyMin;
      kalMax = novyMax;
      kalSoucet += mm;
      ++kalPocet;
    }
  }
  if (kalPocet >= KAL_POCET_MERENI)
  {
    const uint16_t prumer = static_cast<uint16_t>(kalSoucet / kalPocet);
    dokonciKalibraci(prumer);
  }
}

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
  const bool dlouhyDobeh = (digitalRead(PIN_DOBEH_1500_N) == LOW);
  const bool pevnyDosah = (digitalRead(PIN_DOSAH_25_N) == LOW);

  if (pevnyDosah)
    return dlouhyDobeh ? Rezim::PEVNY_25_1500 : Rezim::PEVNY_25_500;
  return dlouhyDobeh ? Rezim::KAL_1500 : Rezim::KAL_500;
}

uint16_t maximalniDosahMm()
{
  if (!pouzivaKalibraci()) return PEVNY_DOSAH_MM;
  if (!kalibracePlatna) return 0;
  return aktualniDnoMm > ODSTUP_OD_DNA_MM
       ? aktualniDnoMm - ODSTUP_OD_DNA_MM : 0;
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
    const bool puvodniPouzivalKalibraci = pouzivaKalibraci();
    rezim = kandidatRezimu;
    if (pouzivaKalibraci() != puvodniPouzivalKalibraci)
    {
      // Pri prechodu mezi 25 cm a kalibraci nesmi zustat predchozi
      // detekce (ani dobeh) a otevrit vodu v jine zone.
      potvrzenyObjekt = false;
      objektKandidat = false;
      objektPraveVZone = false;
      prazdnaZona = false;
      kalibraceProbiha = false;
      if (pouzivaKalibraci())
      {
        // Prechod z pevneho dosahu na AUTO vyzada novou kalibraci.
        kalibracePlatna = false;
        kalibraceDokoncena = false;
        posledniNeuspechKalMs = 0;
      }
      // Pri prechodu na pevnych 25 cm zustava ulozene dno v EEPROM.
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
  objektPraveVZone = false;
  prazdnaZona = false;
}

void restartSenzoruPozdeji(uint32_t ted)
{
  senzorPripraven = false;
  kalibracePlatna = false;
  kalibraceDokoncena = false;
  kalibraceProbiha = false;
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
  if (!senzor.setDistanceMode(VL53L1X::Long)) return false;
  if (!senzor.setMeasurementTimingBudget(TIMING_BUDGET_US)) return false;

  senzor.setROISize(ROI_SIRKA, ROI_VYSKA);
  senzor.startContinuous(PERIODA_MERENI_MS);
  return senzor.last_status == 0;
}

void zpracujVzdalenost(uint16_t mm, bool platne, uint32_t ted)
{
  const bool vZone = platne && mm >= DETEKCE_OD_MM && mm <= maximalniDosahMm();
  // Detekcni zona je vybrana podle U7 (kalibrace nebo pevnych 25 cm).
  objektPraveVZone = vZone;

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
    if (blokaceLimitem && ted - prazdnaZonaOdMs >= RESET_BLOKACE_MS)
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
      kalibracePlatna = false;
      kalibraceDokoncena = false;
      kalibraceProbiha = false;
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
          kalibraceDokoncena = false;
          kalibraceProbiha = false;
          kalibracePlatna = false;
          posledniDataMs = ted;
          zrusDetekci();
          stavSenzoru = SenzorStav::BEZI;
        }
        else restartSenzoruPozdeji(ted);
      }
      break;

    case SenzorStav::BEZI:
      // Kalibrace probiha POUZE s rozpojenymi U7/2-3.
      if (!pouzivaKalibraci() && kalibraceProbiha)
      {
        kalibraceProbiha = false;
        kalibraceDokoncena = false;
        kalibracePlatna = false;
      }
      if (pouzivaKalibraci() && !kalibraceDokoncena && !kalibraceProbiha &&
          (posledniNeuspechKalMs == 0 || ted - posledniNeuspechKalMs >= KAL_RETRY_MS))
      {
        zacniKalibraci(ted);
      }
      if (senzor.dataReady())
      {
        const uint16_t mm = senzor.read(false);
        if (senzor.last_status != 0 || senzor.timeoutOccurred())
        {
          restartSenzoruPozdeji(ted);
          break;
        }
        posledniDataMs = ted;
        const bool platne = (senzor.ranging_data.range_status == VL53L1X::RangeValid);
        if (pouzivaKalibraci() && kalibraceProbiha)
          pridejKalibracniVzorek(mm, platne);
        else if (!pouzivaKalibraci() || kalibraceDokoncena)
          zpracujVzdalenost(mm, platne, ted);
      }
      if (pouzivaKalibraci() && kalibraceProbiha &&
          ted - kalibraceOdMs >= KAL_TIMEOUT_MS)
        dokonciKalibraci(0); // pouzij jenom zalozenu hodnotu, jinak zavri

      if (ted - posledniDataMs > MAX_BEZ_DAT_MS)
        restartSenzoruPozdeji(ted);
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
  // V rezimu 25 cm není kalibrace potrebna; jinak ano.
  const bool dosahPripraven = !pouzivaKalibraci() ||
                             (kalibraceDokoncena && kalibracePlatna);
  bool otevrit = senzorPripraven && dosahPripraven &&
                 !blokaceLimitem && potvrzenyObjekt &&
                 (ted - naposledyObjektMs <= vybranyDobehMs());

  if (otevrit && ventilyOtevrene && ted - otevrenoOdMs >= MAX_PRUTOK_MS)
  {
    blokaceLimitem = true;
    otevrit = false;
  }
  if (otevrit != ventilyOtevrene) nastavVentily(otevrit);
}

void aktualizujLed(uint32_t ted)
{
  bool zelena = false;
  bool cervena = false;

  if (blokaceLimitem)
  {
    cervena = (ted / 125UL) % 2U == 0U; // rychle blikani
  }
  else if (!senzorPripraven || (pouzivaKalibraci() &&
           (!kalibracePlatna || !kalibraceDokoncena)))
  {
    cervena = (ted / 500UL) % 2U == 0U; // chyba/kalibrace
  }
  else if (ventilyOtevrene)
  {
    zelena = (ted / 500UL) % 2U == 0U; // voda tece
  }
  else
  {
    zelena = true; // pripraveno
  }

  // U prototypu Rev.A jsou LED osazene s obracenou polaritou.
  // Proto je jejich indikace nefunkcni; kod je ponechan pro opravenou PCB.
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

  pinMode(PIN_DOBEH_1500_N, INPUT_PULLUP);
  pinMode(PIN_DOSAH_25_N, INPUT_PULLUP);
  pinMode(PIN_USB_ATTACH_N, INPUT_PULLUP);

  nactiUlozeneDno();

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
