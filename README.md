# u360gts ESP32-P4 — antenna tracker FPV 360° (Guition JC4880P443)

Firmware para un tracker de antenas FPV de 360° basado en la placa
**Guition JC4880P443** (**ESP32-P4**, RISC-V doble núcleo @ 360 MHz, 320 KB
SRAM + PSRAM). Deriva de open360tracker/u360gts y del framework Cleanflight
(créditos en `src/u360gts/tracker/defines.h`), GPL-3.0.

Recibe la telemetría del objetivo (MFD, FrSky-D, FrSky-X, RVOSD, LTM,
Crossfire, PITLab, MAVLink) y NMEA de un GPS local, calcula rumbo y
distancia, y apunta las antenas con servos PWM. Muestra un HUD táctil en
LCD 480×800, con audio, WiFi y CLI.

## Hardware

| Subsistema | Detalle |
|---|---|
| SoC | ESP32-P4 (RISC-V doble núcleo 360 MHz), 320 KB SRAM + PSRAM |
| LCD | ST7701 480×800 MIPI-DSI (panel integrado); backlight GPIO 23, RST GPIO 5 |
| Táctil | GT911, I2C interno (Wire) SDA 7 / SCL 8 @ 100 kHz |
| Audio | ES8311 (DAC) + NS4150 (amplificador), I2S: MCLK 13, BCLK 12, WS 10, DOUT 9, PA_EN 11 |
| Brújula | I2C externo SDA 30 / SCL 31 @ 400 kHz: AK8975 / HMC5883L / QMC5883L / RM3100 |
| GPS | UART2: TX 49 / RX 50 (NMEA / u-blox) |
| Telemetría RX | UART1: TX 32 / RX 33 (admite inversión hardware) |
| Puerto virtual | USART3 (sin pines): broadcast por WiFi UDP (forwarding a GCS) |
| Servos | PAN GPIO 28, TILT GPIO 29 (PWM) |
| Buzzer / LED | GPIO 51 / GPIO 52 (JP1) |
| USB | USB-C CDC (`Serial`) + puente UART0 (`Serial0`, espejo de CLI) |

El header de expansión JP1 es solo de 3.3 V; pinout en
`docs/wiring_jc4880p443.svg` (y su versión HTML interactiva).

## Build y flasqueo

Requisito: [PlatformIO](https://platformio.org/) (Core) con la plataforma
`pioarduino/platform-espressif32` (ver `platformio.ini`: board `esp32-p4`,
framework `arduino`).

```bash
pio run                                  # compilar
```

Flasqueo (PowerShell; `PYTHONIOENCODING` evita problemas de codificación en
la salida de PlatformIO):

```powershell
$env:PYTHONIOENCODING = "utf-8"
pio run -t upload --upload-port COMx     # 921600 baud
```

En Linux/macOS: `pio run -t upload --upload-port /dev/ttyUSBx` (o equivalente).

Monitor serie:

```bash
pio device monitor                       # 115200 baud
```

## Conexión y CLI

- **USB-C CDC**: `Serial` @ 115200 (CLI). Al arrancar imprime
  `Ready! (CLI: send RRR)`.
- **UART0** (puente USB-UART): `Serial0`, espejo de la CLI @ 115200.
- **WiFi**: access point `u360gts-P4` en **192.168.50.1**; CLI por **TCP 23**
  (telnet); UDP: ELRS 5005, MLRS 14550 y forwarding de telemetría (FWD)
  14555.

La CLI acepta los comandos clásicos de Cleanflight (`get`, `set`, `save`,
`mmix`, …) más los específicos del tracker.

## Estructura del repo

```
.
├── platformio.ini            # configuración PlatformIO (board, flags, includes)
├── src/
│   ├── main.cpp              # setup()/loop() de Arduino: orquesta la app
│   ├── u360gts_init.c        # init del núcleo u360gts (tracker_setup)
│   ├── ui/                   # UI LVGL 9.6.1: HUD/MENU/SETTINGS/DIAG/WIFI/SCAN/PASS
│   ├── hud_bridge.c          # bridge núcleo <-> UI (protocolo, cal, offsets)
│   ├── audio_ui.cpp/h        # audio ES8311+NS4150 (tarea FreeRTOS "audio_ui")
│   ├── wifi_manager.cpp/h    # WiFi AP + rings CLI TCP / telemetría UDP
│   ├── idf_component.yml     # manifiesto IDF (idf >= 5.1)
│   ├── lcd/                  # driver ST7701 (MIPI-DSI) + BSP
│   ├── touch/                # táctil GT911
│   ├── drivers_esp32p4/      # puertos y drivers del ESP32-P4 (serial, pwm, i2c…)
│   └── u360gts/              # núcleo: tracker/ (RX) + telemetry/flight/io/
│                               sensors/rx/config/common (framework TX Cleanflight)
├── include/
│   ├── pins_config.h         # pines LCD/táctil (fuente única de verdad)
│   ├── platform.h            # shim de plataforma
│   └── target/GUITION_JC4880P443/target.h   # target: puertos, pines, features
└── docs/                     # auditoría, plan, log de refactorización, evidencias
```

## Documentación

- [`docs/auditoría.md`](docs/auditoría.md) — auditoría del código (hallazgos
  verificados con grep/`nm` y recomendaciones priorizadas P0-P3).
- [`docs/plan-refactorizacion.md`](docs/plan-refactorizacion.md) — plan de
  refactorización por fases (0-15) con tests y criterios de aceptación.
- [`docs/refactor-log.md`](docs/refactor-log.md) — registro de ejecución fase
  a fase (commits, bugs encontrados, métricas).
- `docs/refactor/` — evidencias por fase (logs de build y de arranque).
- [`docs/arquitectura.md`](docs/arquitectura.md) — arquitectura, modelo de
  tareas y mapa de puertos.

## Licencia

GPL-3.0 — ver [`LICENSE`](LICENSE). El proyecto deriva de open360tracker/u360gts
y Cleanflight (GPL-3.0); los drivers Espressif del panel/táctil (`src/lcd/`,
`src/touch/`) conservan su cabecera Apache-2.0 original.