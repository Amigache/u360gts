# Arquitectura y concurrencia — u360gts ESP32-P4

Documento companion de `docs/auditoría.md` (§2.3) y `docs/refactor-log.md`
(fases 1-4). Basado en el estado del código tras la fase 13.

## Dos sistemas paralelos

El firmware contiene **dos sistemas de origen distinto** que conviven y se
acoplan mediante variables globales sin namespace (auditoría §2.3):

| Sistema | Origen | Qué hace |
|---|---|---|
| `src/u360gts/tracker/*` | amv-open360tracker-32bits (Raúl Ortega) / open360tracker (Samuel Brucksch) — créditos en `tracker/defines.h` | **RX**: parsea la telemetría del objetivo recibida por UART1 (MFD, FrSky-D, FrSky-X, RVOSD, LTM, Crossfire, PITLab, MAVLink), decodifica NMEA (`TinyGPS.c`), estima posición/EPS (`gps_estimation.c`, `interpolation.c`, `math.c`), detecta protocolo (`protocol_detection.c`), bucle de control + menús + calibración (`main.c`), servo PWM |
| `src/u360gts/{telemetry,flight,io,sensors,rx,config,common}/*` | Cleanflight 1.5-era | **TX + framework**: `telemetry/*` envía telemetría estilo Cleanflight por puertos (frsky, ltm, mavlink, msp, nmea, smartport, mfd, scheduler, reenvío `forward.c`, log EPS); `flight/*` = imu/pid/mixer/navigation/failsafe; `io/*` = serial/CLI/GPS/display/rc_controls; `config/*` = master/profile + EEPROM; `common/*` = utilidades |

Encima de ambos, la **capa de aplicación ESP32-P4** (`src/` raíz + `src/lcd`,
`src/touch`, `src/drivers_esp32p4`): `main.cpp` (setup/loop de Arduino), UI
táctil LVGL 9.6.1 (`src/ui/` + bridge C `hud_bridge.c`; ver
`docs/port-ui-lvgl.md`), audio (`audio_ui.cpp`), WiFi (`wifi_manager.cpp`) y
los drivers de puertos del ESP32-P4.

Puntos de acoplamiento verificados (no son capas independientes):

- `io/gps.c` (bajo `#ifdef GPS`) provee `GPS_coord/GPS_numSat/GPS_altitude`
  que consume la lógica de home de `tracker/main.c` (verificado:
  `tracker/main.c:1163, 1217, 1228-1247`).
- `flight/imu.c` (`imuCalculateHeading`) es el cálculo de rumbo real que
  invoca `getHeading()` de `tracker/main.c`; usa `magneticDeclination` +
  `OFFSET*10`.
- `telemetry/*.c` incluyen `tracker/defines.h` y `tracker/telemetry.h`: el TX
  Cleanflight consume estado del RX tracker (`targetPosition`,
  `trackingStarted`, `homeSet`).

## Cadena de ejecución y modelo de tareas

Entrada: `src/main.cpp` (`setup()`/`loop()` de Arduino) → `u360gts_init()`
(`src/u360gts_init.c`) → `tracker_setup()`. El loop de Arduino llama a
`tracker_loop()` (ciclo de control de antena).

- **Loop cooperativo del núcleo (sin ISR)**: `loop()` = `tracker_loop()` +
  `wifi_mgr_loop()` + UI LVGL (`ui_lvgl_loop()`: `lv_timer_handler` cada
  iteración, tick desde `millis()` vía `lv_tick_set_cb`) +
  `delayMicroseconds(200)`. El núcleo
  tracker (control, menús, calibración, parsers de telemetría) se ejecuta a
  continuación dentro de `tracker_loop()`.
- **Tareas FreeRTOS de app**: `audio_task` (`src/audio_ui.cpp:134`,
  prioridad 2, stack 3072) — reproducción de audio (ES8311/NS4150 vía I2S).
  El WiFi se gestiona de forma cooperativa (`wifi_mgr_loop()` en el loop) +
  las tareas internas del driver ESP-IDF.
- **Rings de red**: `wifi_manager.cpp` inyecta telemetría en el ring UDP
  (`esp32_udp_telemetry_push`, puertos ELRS 5005 / MLRS 14550 / FWD 14555) y
  la CLI en el ring TCP (servidor TCP 23, `esp32_tcp_*`);
  `drivers_esp32p4/serial_esp32p4.c` los consume como si fueran bytes del
  puerto del tracker (UART1), de modo que la CLI y la telemetría funcionan
  igual por USB-CDC, UART0 y WiFi.

## Mapa de puertos

| Puerto/bus | Pines | Uso |
|---|---|---|
| UART1 | TX 32 / RX 33 | Telemetría RX del objetivo (admite inversión hardware) |
| UART2 | TX 49 / RX 50 | GPS local (NMEA / u-blox) |
| USART3 | virtual (sin pines) | Broadcast por WiFi UDP (FWD 14555) |
| I2C interno (Wire/I2CDEV_0) | SDA 7 / SCL 8 @ 100 kHz | Táctil GT911 |
| I2C externo (I2CDEV_1) | SDA 30 / SCL 31 @ 400 kHz | Magnetómetro (AK8975/HMC5883L/QMC5883L/RM3100) |
| USB-C DC | — | CDC `Serial` @ 115200 (CLI) |
| UART0 | — | `Serial0` espejo de CLI @ 115200 |
| MIPI-DSI | — | LCD ST7701 480×800 (backlight GPIO 23, RST GPIO 5) |
| I2S | MCLK 13, BCLK 12, WS 10, DOUT 9, PA_EN 11 | Audio ES8311 + NS4150 |
| PWM | PAN 28, TILT 29 | Servos de las antenas |
| GPIO | BEEP 51, LED0 52 | Buzzer y LED de estado (JP1) |

WiFi: AP `u360gts-P4` @ 192.168.50.1; CLI TCP 23; UDP ELRS 5005, MLRS 14550,
FWD 14555. Fuente de los pines: `include/target/GUITION_JC4880P443/target.h`,
`include/pins_config.h` y `src/audio_ui.cpp`.

## Estado compartido legacy (fases 1-4)

El acoplamiento histórico entre sistemas usaba globales tentativas fusionadas
con `-fcommon` (auditoría §5.1, §6.3 y apéndice A). La refactorización lo
corrigió de forma incremental:

- **Fase 1**: globales fuera de cabeceras (declaraciones `extern` únicas).
- **Fase 2**: enums "colgantes" y typedef anónimos.
- **Fase 3**: bugs funcionales de TinyGPS, includes y prototipos.
- **Fase 4**: separación de estado RX/TX, variables de parsers y retirada de
  `-fcommon`.

Detalle, commits y evidencias: `docs/refactor-log.md`.

## MAVLink (vendorizado)

`src/u360gts/telemetry/mavlink/` contiene solo el subconjunto alcanzable
desde `telemetry/mavlink.c` (fase 12): dialecto `common/` completo (menos
tests), cabeceras raíz del protocolo y `standard.h`/`minimal.h` (incluidos
sin condiciones por el grafo generado). El código generado conserva ~30
warnings `address-of-packed-member` (aceptados; miembros `__packed` de las
structs de mensajes MAVLink).