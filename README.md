# ESP32-S3 Climate Logger & Servo Control

Embedded data logger and actuator control system built on **ESP32-S3** using **ESP-IDF** and **FreeRTOS** (PlatformIO). The firmware continuously samples environmental telemetry from a **BME280** sensor, persists timestamped CSV records in internal Flash (**SPIFFS**), displays live status on an **SSD1306** OLED screen, and controls an **SG90** servo damper automatically with temperature hysteresis or manually via an interactive **UART CLI**.

---

## Features

- **Environmental Sensing (I2C):** Custom ESP-IDF driver for `BME280` (temperature, humidity, atmospheric pressure) with automatic address probing (`0x76` / `0x77`) and Bosch integer compensation formulas.
- **Persistent CSV Logging (SPIFFS):** Thread-safe logging to `/spiffs/log.csv` on a dedicated 1 MB internal Flash partition, surviving resets and power cycles.
- **Actuator Control with Hysteresis (LEDC PWM):** 50 Hz hardware PWM control for `SG90` (`0°` closed / `90°` open) with configurable temperature threshold (default `28.5 °C`, hysteresis `1.0 °C`) and manual override (`0..180°`).
- **Live Telemetry Display (I2C):** Zero-dependency `SSD1306` 128×64 OLED driver sharing the I2C bus (`0x3C`) to show RTC clock, T/H/P readings, record counter, active mode, threshold, and servo angle.
- **Interactive UART CLI & RTC Sync:** Non-blocking FreeRTOS task on `UART0` supporting real-time configuration, internal RTC synchronization, CSV log dump, and log reset.

---

## System Architecture

```text
                    +-------------------------------------------+
                    |             ESP32-S3 (FreeRTOS)           |
                    |                                           |
  BME280 (0x76) <---+-- I2C0 (GPIO 8/9) --> logger_task (Prio 5)|
  SSD1306 (0x3C)<---+                       |  - 5s periodic    |
                    |                       |    vTaskDelayUntil|
  SG90 Servo   <----+-- LEDC PWM (GPIO 4) --+  - Auto hysteresis|
  (Ext +5V PSU)     |                       |  - SPIFFS append  |
                    |                       v                   |
                    |               [Mutex-Protected]           |
                    |               /spiffs/log.csv             |
                    |                       ^                   |
  PC Terminal  <----+-- UART0 (115200) --> uart_cli_task (Prio4)|
                    |                       - RTC sync (TIME)   |
                    |                       - Mode / Threshold  |
                    |                       - DUMP / CLEAR      |
                    +-------------------------------------------+
```

### Project Structure

```text
esp32-climate-logger-servo/
├── platformio.ini            # Board, ESP-IDF framework, monitor filters, partitions
├── partitions.csv            # 1.5 MB factory app + 1 MB SPIFFS storage partition
├── sdkconfig.defaults        # 8 MB Flash configuration
├── include/
│   ├── app_config.h          # Pinout, I2C addresses, default thresholds & paths
│   ├── bme280_i2c.h          # BME280 I2C driver API
│   ├── oled_ssd1306.h        # SSD1306 128x64 OLED framebuffer API
│   ├── servo_ctrl.h          # SG90 LEDC PWM & auto/manual state machine API
│   ├── storage_fs.h          # Mutex-protected SPIFFS CSV logger API
│   └── uart_cli.h            # Interactive UART0 command interface API
└── src/
    ├── main.c                # FreeRTOS initialization & telemetry_logger_task
    ├── bme280_i2c.c
    ├── oled_ssd1306.c
    ├── servo_ctrl.c
    ├── storage_fs.c
    └── uart_cli.c
```

---

## Hardware & Wiring

| Module | Module Pin | Connection | Notes |
| :--- | :--- | :--- | :--- |
| **BME280** (I2C) | `VIN` / `GND` | `ESP32 3V3` / `GND` | 3.3V logic only |
| **BME280** (I2C) | `SDA` / `SCL` | `GPIO 8` / `GPIO 9` | Shared I2C bus (`0x76` / `0x77`) |
| **SSD1306** (128×64) | `VCC` / `GND` | `ESP32 3V3` / `GND` | 3.3V logic |
| **SSD1306** (128×64) | `SDA` / `SCL` | `GPIO 8` / `GPIO 9` | Shared I2C bus (`0x3C`) |
| **SG90 Servo** | `VCC` (Red) / `GND` (Brown) | External PSU `+5V` / `GND` | Isolated 5V rail prevents brownout resets |
| **SG90 Servo** | `SIG` (Orange) | `GPIO 4` | 50 Hz LEDC PWM (`500–2400 µs`) |
| **Power Isolation** | External PSU `GND` | `ESP32 GND` | Common ground required; do **not** link PSU `+5V` to ESP32 `5V` |

---

## UART CLI Commands

Connect to the ESP32-S3 `COM` (UART) port at **115200 baud (8-N-1, LF)**:

| Command | Example | Description |
| :--- | :--- | :--- |
| `HELP` | `HELP` | Print all available CLI commands |
| `STATUS` | `STATUS` | Display RTC time, live BME280 readings, control mode, threshold, servo angle, and SPIFFS usage |
| `TIME` | `TIME 2026-12-23 21:05:00` | Set internal RTC timestamp (call without args to print current time) |
| `AUTO` | `AUTO` | Enable automatic temperature-driven servo control with hysteresis |
| `MANUAL` / `MAN` | `MANUAL 45` | Switch to manual mode and move servo to angle `0..180°` |
| `OPEN` / `CLOSE` | `OPEN` | Manual shortcuts for `90°` (open) and `0°` (closed) |
| `THRESH` | `THRESH 27.5` | Update automatic trigger threshold (`°C`) at runtime |
| `DUMP` | `DUMP` | Stream the entire `/spiffs/log.csv` file over UART |
| `CLEAR` | `CLEAR` | Wipe `/spiffs/log.csv` and reset the record counter |

---

## Build & Flash

Requires [PlatformIO](https://platformio.org/) (CLI or VS Code extension):

```bash
# Build firmware
pio run

# Flash over UART and open interactive monitor
pio run -t upload -t monitor
```

---

## Verification & Sample Output

### `STATUS` Output

```text
--- SYSTEM STATUS ---
RTC Time : 2026-12-23 21:06:44
BME280   : T=26.77 C | H=57.88 % | P=1001.51 hPa
Control  : mode=AUTO | threshold=28.50 C (hyst=1.0 C) | servo=0 deg
SPIFFS   : records=17 | used=2510 / 956561 B
---------------------
```

### `DUMP` CSV Output (Persisted in SPIFFS)

```csv
timestamp,temp_c,hum_pct,press_hpa,mode,servo_deg
2026-12-23 21:05:23,26.69,58.27,1001.54,AUTO,0
2026-12-23 21:05:28,26.70,56.88,1001.51,AUTO,0
2026-12-23 21:05:33,26.69,56.24,1001.52,AUTO,0
2026-12-23 21:05:38,26.69,57.58,1001.52,MANUAL,90
2026-12-23 21:06:13,26.71,57.25,1001.54,MANUAL,45
2026-12-23 21:06:23,26.73,59.08,1001.53,AUTO,0
2026-12-23 21:06:53,26.78,56.83,1001.52,AUTO,0
```

---

## Demo

<!-- Drag and drop your demo .mp4 directly into this section in GitHub's README editor to embed a native video player -->

https://github.com/user-attachments/assets/16ccba00-8c39-4fce-b0b9-c4be9cd81f3b
