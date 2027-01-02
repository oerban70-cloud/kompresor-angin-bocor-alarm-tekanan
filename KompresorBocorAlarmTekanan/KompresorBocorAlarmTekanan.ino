/*
 * Video YouTube (Short): https://youtube.com/shorts/eZqG63NlmZU
 * Video tutorial lengkap: https://www.youtube.com/watch?v=w9FqfecrDBY
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */
// Kompresor Angin Bocor Pelan? Alarm Tahu Tekanan Turun!
// ESP32 + sensor tekanan analog tangki + buzzer + 3 LED
// + LCD I2C + tombol pantau/bisu (+ Telegram opsional).
//
// Cara kerja:
//  - Sensor tekanan (transducer 0-10 bar, keluaran
//    0,5-4,5 V, catu 5 V) dipasang di sambungan tee pada
//    jalur tangki SEBELUM regulator. Rating sensor wajib
//    di atas tekanan maksimum tangki. JANGAN mengubah
//    katup pengaman; kosongkan tangki sebelum memasang.
//  - Keluaran sensor lewat pembagi tegangan 10k/20k
//    (4,5 V menjadi 3,0 V) dibaca di GPIO34, dirata-rata,
//    lalu dikonversi jadi bar hasil kalibrasi dua titik.
//  - Tekan tombol singkat saat kompresor mati, keran
//    angin tertutup, tangki sudah dingin: tekanan awal
//    dicatat sebagai acuan mode PANTAU.
//  - Turun >= TURUN_WASPADA_BAR dari acuan -> WASPADA
//    (LED kuning). Turun >= TURUN_ALARM_BAR -> ALARM
//    BOCOR: buzzer bunyi putus-putus, LED merah, LCD
//    "ALARM BOCOR", Telegram opsional terkirim SEKALI.
//  - Tekan tombol lama (>= 2 detik) membisukan buzzer
//    30 menit (LED/LCD tetap). Tekan singkat lagi untuk
//    mencatat acuan baru sesudah bocor diperbaiki.
//  - Batas jujur: alat hanya tahu tekanan turun, tidak
//    tahu titik bocornya; pemakaian angin ikut terbaca,
//    jadi mode pantau hanya sah saat keran tertutup.
//
// Wiring:
//  - Sensor tekanan: VCC -> 5V, GND -> GND,
//    OUT -> resistor 10k -> GPIO34, GPIO34 -> resistor
//    20k -> GND (pembagi tegangan 10k/20k)
//  - Buzzer aktif 5V: + -> 5V (VIN), - -> kolektor 2N2222,
//    emitor 2N2222 -> GND, basis <- GPIO13 lewat 1k
//  - LED merah/kuning/hijau: GPIO25/26/27, seri 220 ke GND
//  - Tombol pantau/bisu: GPIO14 ke GND (INPUT_PULLUP)
//  - LCD I2C 0x27: SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V
//  - Daya: adaptor USB 5V ke VIN + GND
//
// Kalibrasi: buka Serial Monitor 115200, catat ADC saat
// tangki kosong (0 bar) dan saat tekanan kerja sesuai
// manometer, sesuaikan ADC_NOL_BAR dan ADC_PENUH_BAR
// beserta BAR_PENUH. Nilai awal di bawah dari hitungan
// teori: sensor 0,5 V = 0 bar dan 4,5 V = 10 bar, sesudah
// pembagi 2/3 menjadi 0,33 V dan 3,0 V di GPIO34; ADC
// 12-bit acuan 3,3 V memberi kira-kira 413 dan 3724.
//
// Library (Library Manager):
//  - LiquidCrystal_I2C 1.1.2
//  - UniversalTelegramBot 1.3.0 + ArduinoJson 6.21.5
//    (hanya bila USE_TELEGRAM 1; ArduinoJson wajib v6)
// Compile: arduino-cli compile --fqbn esp32:esp32:esp32
//   KompresorBocorAlarmTekanan

enum StatusTangki { BELUM_PANTAU, RAPAT, WASPADA, ALARM_BOCOR };

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- KONFIGURASI ----------
#define USE_TELEGRAM 0  // 1 = kirim Telegram, 0 = alarm lokal saja

#define PIN_SENSOR_TEKANAN 34  // ADC1, input analog saja
#define PIN_BUZZER 13          // ke basis 2N2222 lewat 1k
#define PIN_LED_MERAH 25
#define PIN_LED_KUNING 26
#define PIN_LED_HIJAU 27
#define PIN_TOMBOL 14          // INPUT_PULLUP, tekan = LOW
#define PIN_I2C_SDA 21
#define PIN_I2C_SCL 22
#define ALAMAT_LCD 0x27
#define KOLOM_LCD 16
#define BARIS_LCD 2

// Kalibrasi ADC 12-bit (0..4095) sensor tekanan.
#define ADC_NOL_BAR 413     // tangki kosong, sensor 0,5 V
#define ADC_PENUH_BAR 3724  // sensor 4,5 V sesudah pembagi
#define BAR_PENUH 10.0f     // tekanan pada ADC_PENUH_BAR
#define TURUN_WASPADA_BAR 0.3f
#define TURUN_ALARM_BAR 0.5f

#define JUMLAH_SAMPEL_RATA 16
#define JEDA_SAMPEL_MS 10
#define INTERVAL_BACA_MS 1000
#define KONFIRMASI_ALARM_DETIK 5
#define DURASI_BISU_MS (30UL * 60UL * 1000UL)  // bisu 30 menit
#define TEKAN_LAMA_MS 2000
#define DURASI_BUNYI_MS 250
#define DURASI_DIAM_MS 250
#define TIMEOUT_WIFI_MS 20000

// Isi sendiri bila USE_TELEGRAM 1. Jangan commit token asli.
const char *WIFI_SSID = "";
const char *WIFI_PASS = "";
const char *TELEGRAM_TOKEN = "";
const char *TELEGRAM_CHAT_ID = "";

#if USE_TELEGRAM
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
WiFiClientSecure klienAman;
UniversalTelegramBot bot(TELEGRAM_TOKEN, klienAman);
#endif

LiquidCrystal_I2C lcd(ALAMAT_LCD, KOLOM_LCD, BARIS_LCD);

StatusTangki status = BELUM_PANTAU;
float tekananBar = 0.0f;
float tekananAcuanBar = 0.0f;
int detikAlarm = 0;
unsigned long bisuSampaiMs = 0;
unsigned long bacaTerakhirMs = 0;
bool telegramTerkirim = false;

float bacaTekananBar() {
  long total = 0;
  for (int i = 0; i < JUMLAH_SAMPEL_RATA; i++) {
    total += analogRead(PIN_SENSOR_TEKANAN);
    delay(JEDA_SAMPEL_MS);
  }
  float adc = (float)total / JUMLAH_SAMPEL_RATA;
  float bar = (adc - ADC_NOL_BAR) * BAR_PENUH /
              (float)(ADC_PENUH_BAR - ADC_NOL_BAR);
  if (bar < 0.0f) bar = 0.0f;
  if (bar > BAR_PENUH) bar = BAR_PENUH;
  Serial.printf("ADC rata-rata %.0f -> %.2f bar\n", adc, bar);
  return bar;
}

void tampilLcd(const char *baris1) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(baris1);
  lcd.setCursor(0, 1);
  lcd.print(tekananBar, 1);
  lcd.print(" bar");
  if (status != BELUM_PANTAU) {
    lcd.print(" -");
    lcd.print(tekananAcuanBar - tekananBar, 1);
  }
}

void aturLed() {
  digitalWrite(PIN_LED_MERAH, status == ALARM_BOCOR ? HIGH : LOW);
  digitalWrite(PIN_LED_KUNING, status == WASPADA ? HIGH : LOW);
  digitalWrite(PIN_LED_HIJAU, status == RAPAT ? HIGH : LOW);
}

void bunyikanBuzzer() {
  if (status != ALARM_BOCOR || millis() < bisuSampaiMs) {
    digitalWrite(PIN_BUZZER, LOW);
    return;
  }
  unsigned long fase = millis() % (DURASI_BUNYI_MS + DURASI_DIAM_MS);
  digitalWrite(PIN_BUZZER, fase < DURASI_BUNYI_MS ? HIGH : LOW);
}

#if USE_TELEGRAM
void kirimTelegramAlarm() {
  if (telegramTerkirim || WiFi.status() != WL_CONNECTED) return;
  String pesan = "ALARM BOCOR: tekanan tangki kompresor turun dari ";
  pesan += String(tekananAcuanBar, 1);
  pesan += " bar ke ";
  pesan += String(tekananBar, 1);
  pesan += " bar tanpa pemakaian. Periksa selang dan sambungan.";
  if (bot.sendMessage(TELEGRAM_CHAT_ID, pesan, "")) {
    telegramTerkirim = true;
  }
}
#endif

void mulaiPantau() {
  tekananAcuanBar = tekananBar;
  status = RAPAT;
  detikAlarm = 0;
  telegramTerkirim = false;
  Serial.printf("Mode pantau mulai, acuan %.2f bar\n", tekananAcuanBar);
  tampilLcd("PANTAU MULAI");
  aturLed();
}

void periksaTombol() {
  static bool ditekan = false;
  static unsigned long tekanMulaiMs = 0;
  bool sekarang = digitalRead(PIN_TOMBOL) == LOW;
  if (sekarang && !ditekan) {
    ditekan = true;
    tekanMulaiMs = millis();
  } else if (!sekarang && ditekan) {
    ditekan = false;
    if (millis() - tekanMulaiMs >= TEKAN_LAMA_MS) {
      bisuSampaiMs = millis() + DURASI_BISU_MS;
      Serial.println("Buzzer dibisukan 30 menit");
    } else {
      mulaiPantau();
    }
  }
}

void evaluasiStatus() {
  if (status == BELUM_PANTAU) {
    tampilLcd("TEKAN TOMBOL");
    aturLed();
    return;
  }
  float turun = tekananAcuanBar - tekananBar;
  if (turun >= TURUN_ALARM_BAR) {
    detikAlarm++;
    if (detikAlarm >= KONFIRMASI_ALARM_DETIK &&
        status != ALARM_BOCOR) {
      status = ALARM_BOCOR;
#if USE_TELEGRAM
      kirimTelegramAlarm();
#endif
    }
  } else {
    detikAlarm = 0;
    if (status == ALARM_BOCOR && turun < TURUN_WASPADA_BAR) {
      status = RAPAT;
      telegramTerkirim = false;
    } else if (status != ALARM_BOCOR) {
      status = turun >= TURUN_WASPADA_BAR ? WASPADA : RAPAT;
    }
  }
  if (status == ALARM_BOCOR) tampilLcd("ALARM BOCOR");
  else if (status == WASPADA) tampilLcd("WASPADA TURUN");
  else tampilLcd("RAPAT AMAN");
  aturLed();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED_MERAH, OUTPUT);
  pinMode(PIN_LED_KUNING, OUTPUT);
  pinMode(PIN_LED_HIJAU, OUTPUT);
  pinMode(PIN_TOMBOL, INPUT_PULLUP);
  analogReadResolution(12);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  lcd.init();
  lcd.backlight();
#if USE_TELEGRAM
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long mulai = millis();
  while (WiFi.status() != WL_CONNECTED &&
         millis() - mulai < TIMEOUT_WIFI_MS) {
    delay(250);
  }
  klienAman.setInsecure();
#endif
  tekananBar = bacaTekananBar();
  tampilLcd("TEKAN TOMBOL");
}

void loop() {
  periksaTombol();
  bunyikanBuzzer();
  if (millis() - bacaTerakhirMs >= INTERVAL_BACA_MS) {
    bacaTerakhirMs = millis();
    tekananBar = bacaTekananBar();
    evaluasiStatus();
  }
  delay(20);
}
