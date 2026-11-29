# Changelog / Історія змін

## Unreleased

- Encoder A/B/SW with OLED command menu, hold progress, erase confirmation and a 60-second screen timeout.
- Flash archive browsing and stable RAM snapshots on OLED; new UART `read RAM` / `read ram` command.
- `sleep` from UART and the menu; GPIO wake-up, release-before-sleep handling and continued background logging.
- Bounded flash browsing requests, pending measurement priority, host regression tests and hardware acceptance scenarios.
- Енкодер, підтвердження очищення, перегляд flash/RAM та команда `sleep`; підключення описано в [docs/encoder.md](docs/encoder.md).

## 1.0.0 - 2026-11-29

### English

Implemented the basic coursework project requirements: an autonomous environmental data logger based on ESP32-S3, ESP-IDF and FreeRTOS.

- BME280 temperature, humidity and pressure measurements over SPI, with sampling and SSD1306 OLED updates every second.
- DS1307 RTC over I²C, UTC timestamps and configurable local-time display.
- Logging every 30 seconds to a daily circular flash archive covering the current UTC day and 30 previous days (up to 89,280 measurements over 31 complete days).
- A 64-record RAM buffer, automatic and manual flush, daily rotation, CRC32 validation and archive index recovery after restart.
- Protection against duplicate time intervals and backward clock changes.
- UART0 command interface through the board's USB–UART bridge; separate USB Serial/JTAG diagnostics; CR, LF and CRLF line endings.
- Light Sleep with timer/UART wake-up and a 30-second command inactivity timeout.
- Task Watchdog with independent operation deadlines, panic and automatic restart.
- KiCad CAD sources: project, main and module schematics, two-layer PCB revision A4 (101.5 × 58 mm), custom symbol/footprint libraries, placement data, routing tools, previews and hardware handoff documentation.
- Build instructions, wiring, archive format, watchdog documentation and hardware acceptance scenarios.

Commands: `status`, `log on`, `log off`, `flush`, `read`, `read first count`, `time set YYYY-MM-DDTHH:MM:SSZ`, `erase`, `help`. See the [bilingual release notes](docs/releases/1.0.0.md) for command descriptions and limitations.

### Українською

Реалізовано базове завдання курсового проєкту: автономний реєстратор мікроклімату на ESP32-S3, ESP-IDF та FreeRTOS.

- Вимірювання температури, вологості й тиску датчиком BME280 через SPI; опитування та оновлення OLED SSD1306 щосекунди.
- Годинник DS1307 через I²C, часові позначки UTC та налаштовуване відображення місцевого часу.
- Запис кожні 30 секунд у добовий кільцевий flash-архів: поточний день UTC і 30 попередніх (до 89 280 вимірювань за 31 повну добу).
- RAM-буфер на 64 записи, автоматичне й ручне збереження, добова ротація, перевірка CRC32 та відновлення індексу після перезапуску.
- Захист від дублювання часових інтервалів і переведення годинника назад.
- Командний інтерфейс UART0 через USB–UART міст плати; окрема діагностика USB Serial/JTAG; завершення рядків CR, LF та CRLF.
- Light Sleep із пробудженням за таймером або UART та таймаутом бездіяльності командного інтерфейсу 30 секунд.
- Task Watchdog із незалежними строками виконання операцій, panic та автоматичним перезапуском.
- CAD-матеріали KiCad: проєкт, головна схема та схема модулів, двошарова плата ревізії A4 (101,5 × 58 мм), власні бібліотеки символів і посадкових місць, дані розміщення, інструменти трасування, зображення та документація для передачі плати.
- Інструкції зі збирання, підключення, формату архіву, роботи watchdog і сценарії апаратного приймання.

Команди: `status`, `log on`, `log off`, `flush`, `read`, `read first count`, `time set YYYY-MM-DDTHH:MM:SSZ`, `erase`, `help`. Призначення команд та обмеження наведено у [двомовному описі релізу](docs/releases/1.0.0.md).
