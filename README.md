# Alarm Bocor Kompresor Angin — ESP32 + Sensor Tekanan

Kompresor angin yang bocor pelan membuat tekanan tangki
turun sendiri dan motor hidup berulang tanpa ada yang
memakai angin. Alat ini mencatat tekanan tangki saat
kompresor tidak dipakai, lalu membunyikan alarm kalau
tekanannya turun melewati ambang.

Video YouTube (Short): https://youtube.com/shorts/eZqG63NlmZU
Video tutorial lengkap: https://www.youtube.com/watch?v=w9FqfecrDBY
Channel: Sagalana — https://www.youtube.com/@sagalana8347

## Cara kerja

- Sensor tekanan analog (transducer 0-10 bar, keluaran
  0,5-4,5 V, catu 5 V) dipasang di sambungan tee pada
  jalur tangki sebelum regulator. Rating sensor wajib di
  atas tekanan maksimum tangki; jangan mengubah katup
  pengaman, dan kosongkan tangki sebelum memasang.
- Keluaran sensor lewat pembagi tegangan 10k/20k
  (4,5 V menjadi 3,0 V) dibaca ESP32 di GPIO34, lalu
  dikonversi jadi bar hasil kalibrasi dua titik.
- Tekan tombol singkat saat kompresor mati, keran angin
  tertutup, tangki sudah dingin: tekanan awal dicatat
  sebagai acuan mode pantau.
- Turun 0,3 bar dari acuan: waspada (LED kuning). Turun
  0,5 bar selama 5 detik: alarm bocor — buzzer bunyi
  putus-putus, LED merah, LCD "ALARM BOCOR", Telegram
  opsional terkirim sekali ke HP pemilik.
- Tekan tombol lama membisukan buzzer 30 menit.

## Wiring

| Bagian | Pin ESP32 | Catatan |
|---|---|---|
| Sensor tekanan VCC | 5V | transducer 0-10 bar di tee tangki |
| Sensor tekanan GND | GND | |
| Sensor tekanan OUT | GPIO34 | lewat pembagi 10k/20k |
| Buzzer aktif 5V + | 5V (VIN) | - ke kolektor 2N2222 |
| Basis 2N2222 | GPIO13 | lewat resistor 1k, emitor GND |
| LED merah | GPIO25 | seri 220 ohm ke GND, alarm |
| LED kuning | GPIO26 | seri 220 ohm ke GND, waspada |
| LED hijau | GPIO27 | seri 220 ohm ke GND, rapat |
| Tombol pantau/bisu | GPIO14 | ke GND, pull-up internal |
| LCD I2C SDA/SCL | GPIO21/GPIO22 | alamat 0x27, VCC 5V |
| Daya | VIN 5V | adaptor USB 5V PLN |

Skema lengkap: `schematic.png`.

## Kalibrasi

Buka Serial Monitor 115200, catat ADC saat tangki kosong
dan saat tekanan kerja sesuai manometer, sesuaikan
`ADC_NOL_BAR`, `ADC_PENUH_BAR`, dan `BAR_PENUH` di
sketch. Nilai awal dari hitungan teori sensor
0,5 V = 0 bar dan 4,5 V = 10 bar sesudah pembagi 2/3.

## Batas jujur

Alat ini hanya tahu tekanan turun, tidak tahu titik
bocornya — cari bocor tetap pakai air sabun. Pemakaian
angin ikut terbaca sebagai penurunan, jadi mode pantau
hanya sah saat keran angin tertutup. Tangki yang masih
panas tekanannya turun alami saat mendingin; mulai
pantau sesudah tangki dingin.

## Compile terverifikasi

arduino-cli 1.6.0, board esp32:esp32:esp32 (ESP32 core
4.0.0): sketch 325.353 byte (24%), RAM global 24.736
byte (7%). Jalur Telegram (USE_TELEGRAM 1): 1.097.969
byte (83%), RAM 52.024 byte (15%).

Library: LiquidCrystal_I2C, UniversalTelegramBot +
ArduinoJson 6.21.5 (hanya untuk Telegram) — ZIP-nya ada
di folder `libraries/`.

Lisensi MIT.
