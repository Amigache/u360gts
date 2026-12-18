# Informe forense — "pantallazo celeste + reinicio" (u360gts ESP32-P4)

Análisis de la causa raíz del reinicio intermitente observado **una vez, en reposo,
en la página MENU**: un destello celeste en el panel seguido de un reinicio del
sistema. Documento de solo lectura; no modifica código.

- **Fecha de análisis:** 18 de diciembre de 2026
- **Build analizada:** rama `feat/ui-lvgl` @ `12d328b` (port UI LVGL, PR #2)
- **Firmware:** `firmware.elf` SHA256 `DBBF5474DE731AC9415F75CBAA931105DD4B5CDAAB34E2EED81992CDC14CB78C`
- **Placa:** Guition JC4880P443 (ESP32-P4 + ESP32-C6 vía `esp_hosted`/SDIO), alimentada por USB del PC

---

## 1. Veredicto

**El evento fue un pánico por Task Watchdog (TWDT), no un brownout ni un fallo de
acceso a memoria.** `loopTask` (núcleo 1) dejó de alimentar el watchdog durante
más de 10 s; el TWDT hizo `panic → reinicio`. El destello celeste es un
**efecto colateral cosmético** del reinicio (el panel DSI pierde la señal y muestra
su estado por defecto antes de re-inicializar), no la causa.

La red de seguridad funcionó como estaba diseñada: el TWDT detectó el cuelgue y
reinició; el guard de boot-loop (`u360gtsWdtBootGuard`) contó el reinicio en NVS
(`wdt_count = 1`) y el sistema arrancó de nuevo correctamente.

| Hipótesis | ¿Descartada? | Evidencia |
|---|---|---|
| Brownout / alimentación USB insuficiente | **Sí** | Brownout detector nivel 7 activo y **no** disparó; `esp_reset_reason()` = TASK_WDT |
| Crash por acceso a memoria (Guru / load-store fault) | **Sí** | No hay MCAUSE/MTVAL de excepción; el volcado entra vía `abort()` del TWDT |
| Bucle infinito en código de aplicación | **Sí** | `loop()` es un conjunto de máquinas de estado no bloqueantes; las 13 tareas de trabajo estaban bloqueadas sanamente |
| **Colapso del planificador FreeRTOS (starvation de loopTask)** | **Es la causa** | Ver §3 y §4 |

---

## 2. Metodología

La captura serie pasiva (COM49) no logró reproducir el evento, pero el
sdkconfig del core tiene **volcado de núcleo a flash** activo
(`CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH=y`, formato ELF, CRC32, permite sobrescritura).
El pánico dejó su volcado en la partición `coredump` (offset `0xFF0000`), legible
sin necesitar replicar el fallo:

1. **Lectura de la partición** con `esptool read-flash 0xFF0000 0x10000` → `coredump_p4.bin`
   (22.111 bytes útiles; cabecera `core_dump_header_t` de 24 B + ELF core en el offset 24).
2. **Verificación de procedencia:** el SHA256 guardado en la nota `ESP_CORE_DUMP_INFO`
   coincide con el `firmware.elf` actual → el volcado es de la build flasheada.
   (El check de app-sha de `espcoredump.py` es un falso negativo: le falta
   `project_description.json`.)
3. **Decodificación propia** con `pyelftools` (disponible en el penv): notas
   `ESP_CORE_DUMP_INFO`, `ESP_EXTRA_INFO`, `ESP_PANIC_DETAILS` y las 17 notas
   `CORE`/`NT_PRSTATUS` (contextos RISC-V, layout de `esp_coredump/corefile/riscv.py`:
   `pr_pid`@24 = TCB, 32 registros@72).
4. **Symbolización** contra la `.symtab` de `firmware.elf` y **desensamblado** con
   `riscv32-esp-elf-objdump` para interpretar los PCs.

---

## 3. Evidencia del volcado

### 3.1 Texto del pánico (`ESP_PANIC_DETAILS`, 110 B)

```
Task watchdog got triggered. The following tasks/users did not reset the watchdog in time:
 - loopTask (CPU 1)
```

`ESP_EXTRA_INFO` = `{crashed_task_tcb = 0x4ff26eb0, isr_context = 0}` → el volcado
lo escribió el núcleo que corría `IDLE1` (contexto de tarea, no ISR).

### 3.2 Estado de las 17 tareas en el instante del pánico

| Tarea (TCB) | Núcleo | PC (mepc) | Interpretación |
|---|---|---|---|
| IDLE0 (0x4ff268f8) | 0 | `esp_cpu_wait_for_intr+0x1a` | Idle normal (WFI) |
| IDLE1 (0x4ff26eb0) | 1 | `esp_cpu_wait_for_intr+0x1a` | Idle normal (WFI) — tarea "crashed" del volcado |
| **loopTask (0x4ff3dc50)** | **1** | **`esp_crosscore_int_send+0x6a`** | **A mitad de yield** (llamado desde `vPortYield+0x30`) |
| Tmr Svc (0x4ff278a8) | — | `esp_crosscore_int_send+0x6a` | A mitad de yield |
| tiT, ipc0, ipc1, audio_ui, esp_timer, rpc_tx, rpc_rx, sdio_write, sdio_read, sdio_rx_buf, sdio_process_rx, arduino_events, sys_evt (13) | mixto | `vPortExitCriticalMultiCore+0x7e` | **Bloqueadas sanamente** (ver abajo) |

Las 13 tareas comparten `mepc` solo porque es el punto donde cada una guardó su marco
al bloquearse (salida de sección crítica antes de ceder). Sus registros son
coherentes y revelan que estaban **bloqueadas en primitivas FreeRTOS normales**,
esperando trabajo — no atascadas:

| Tarea | `ra` (llamante) | Primitive |
|---|---|---|
| tiT, audio_ui, arduino_events, sys_evt | `xQueueReceive+0xfe` | cola vacía |
| ipc0, ipc1, esp_timer | `ulTaskGenericNotifyTake+0x78` | notify pendiente |
| rpc_tx, sdio_write, sdio_read, sdio_rx_buf, sdio_process_rx, rpc_rx | `xQueueSemaphoreTake+0x102` | semáforo |

**Conclusión de estado:** en el instante del pánico ambos núcleos estaban prácticamente
idle (IDLE0/IDLE1 en WFI), todas las tareas de trabajo bloqueadas esperando, y
`loopTask` + `Tmr Svc** a mitad de un yield. Nada indica un bucle infinito de aplicación.

### 3.3 Por qué el guard de boot "no aparecía" en la captura

El guard `u360gtsWdtBootGuard()` sí se ejecutó e imprimió su `ESP_LOGE`("Reinicio por
WATCHDOG"), pero `CONFIG_ESP_CONSOLE_UART_NUM=0` enruta **todos** los `ESP_LOG*` por
**UART0 (puente USB-UART)**, mientras la captura serie estaba en el **USB nativo
(HWCDC, donde va `Serial.printf`)**. Por eso el guard no se veía en el log: no es que
no ocurriera, es que salía por otro puerto. `wdt_count = 1` en NVS confirma que el
guard contó exactamente un reinicio por WDT.

---

## 4. Análisis de causa raíz

El patrón de estados (§3.2) es la firma de un **colapso del planificador FreeRTOS**:
a `loopTask` se le debía un cambio de contexto (estaba haciendo yield) pero **el
planificador nunca lo sirvió**, de modo que `loopTask` no volvió a ejecutarse y no
alimentó el TWDT. Transcurridos 10 s (timeout reconfigurado en `setup()`), el TWDT
hizo panic y reinició. Las demás tareas estaban bloqueadas/idle de forma normal, lo
descarta como origen: **el fallo es a nivel de planificador/núcleo, no de la aplicación.**

El disparador sospechoso es la **actividad WiFi**: en el momento del evento el STA
`DIGIFIBRA-xZYF` fallaba cíclicamente (`NO_AP_FOUND`, rssi −128, n=219 en 54 min),
es decir, había un ciclo de scan/connect de fondo — ya entonces espaciado a 15 s
fijos (n=219 ≈ 54·60/15), no un bucle desbocado, pero con presión continua sobre
los núcleos (ver §6.3 para la mitigación aplicada). Esto encaja con la clase
de issue descrito en §5.

> **Limitación honesta:** el volcado solo incluye las ventanas de TCB+pila de las
> tareas (rango `0x4ff21c80..0x4ff45094`), **no** el `.data`/`.bss`, por lo que no
> puede leerse `xYieldPending`/`uxSchedulerSuspended` directamente para confirmar la
> firma "yield owed, never serviced" de #18743. La conclusión se apoya en la
> coherencia de los estados de las 17 tareas + el texto del pánico + NVS.

---

## 5. Correlación con issues conocidos

Búsqueda de issues conocidos (punto 1 de la investigación):

### 5.1 #18743 — "Wi-Fi STA intermitentemente colapsa todo el planificador FreeRTOS"  → COINCIDENCIA DE FIRMA

- **Firma:** `uxSchedulerSuspended=0 / xPendedTicks=0 / xYieldPending=1` (cambio de
  contexto debido pero nunca servido), CPU en `esp_cpu_wait_for_intr` (waiti); solo
  el watchdog recupera. Intermitente, sin disparador determinista.
- **Coincidencia con nuestro caso:** `loopTask` a mitad de yield, IDLE0/IDLE1 en WFI,
  starvation de `loopTask` → TWDT. El segundo caso reportado (dr-harper: ESP32-S3
  **dual-core + PSRAM + Arduino-ESP32 3.3.9**) encaja con nuestro perfil: "loopTask
  deja de progresar de repente; ambos núcleos acaban en IDLE; el watchdog reinicia;
  ~3 eventos/24 h", con telemetría de ticks mostrando `loopTask` pasando a 0 de CPU.
- **Salvedad:** #18743 se reportó sobre **ESP32-S3 con el driver WiFi nativo** (blob
  cerrado). Nuestro P4 usa **`esp_hosted`** (WiFi en el C6 vía SDIO), así que el código
  del driver difiere; lo que se comparte es la **clase de fallo** (colapso del
  planificador bajo actividad WiFi → TWDT), no necesariamente la misma línea de código.
- **Estado:** abierto (assignado a Espressif `hansw123`), **sin fix**. Hipótesis del
  colaborador: una llamada que bloquea dentro de una sección crítica (interrupciones
  deshabilitadas) impide la planificación.

### 5.2 #19369 — "ESP32-P4 v3.2: fallos de acceso intermitentes (livelock del arbitrario de caché)" → DESCARTADO para este build

- **Mecanismo:** bug de hardware del arbitrario de caché L1-D del P4; un núcleo girando
  en un bucle tight sobre una dirección cacheable puede hacer livelock del otro núcleo.
  Espressif (`xiaojie76`) confirmó que **afecta a todas las revisiones de P4**, pero el
  **disparador** es que IDF **v6.1+** escribe `l1_dcache_undef_op = 2` (arbitración
  aleatoria) en `cache_hal_init()`. Con `undef_op = 0` (round-robin, default de reset)
  el problema no se produce.
- **Por qué lo descartamos:** nuestro build usa **IDF 5.4.0** (`framework-espidf/version.txt`),
  anterior a esa API; un grep de todo el framework no encuentra `undef_op` /
  `cache_ll_preload_set_strategy` en ninguna parte → el campo se queda en 0 (modo seguro).
  **Nuestro build no tiene el disparador del livelock.**
- **Relevancia futura:** si se actualiza a IDF 6.x, este issue obliga a aplicar el
  workaround (`l1_dcache_undef_op = 0` / parche `CONFIG_CACHE_ARBITER_LIVELOCK_FIX`).
  Anotado como aviso, no como causa.

### 5.3 Relacionados

- **#3458** — `esp_wifi_stop` puede bloquearse indefinidamente (mencionado en #18743).
- Documentación IDF de Watchdogs: el TWDT es el mecanismo de recuperación previsto para
  starvation de tareas; recomienda `esp_task_wdt_add_user()`/`reset_user()` para localizar
  la ruta que más tarda.

---

## 6. Recomendaciones

1. **No desactivar el TWDT ni subir el timeout.** Es la red de seguridad que detectó
   un congelamiento real y permitió recuperarse. Sin él, el síntoma habría sido
   "pantalla congelada" permanente.
2. **Monitorizar la frecuencia.** Fue un evento aislado; el caso análogo de #18743
   reporta ~3/24 h. Si la placa muestra recurrencia, priorizar 3 y 4.
3. **Reducir la agresividad del scan/connect WiFi — APLICADO.** El STA `DIGIFIBRA-xZYF`
   fallaba cíclicamente (`NO_AP_FOUND`, rssi −128, n=219 en 54 min). matiz: los
   reintentos **ya estaban espaciados** a 15 s fijos (`wifi_mgr_loop`, con
   `setAutoReconnect(false)`); n=219 ≈ 54 min / 15 s confirma que no había un bucle
   desbocado, sino una **presión de fondo fija de ~4 intentos/min**. Mitigación
   implementada en `src/wifi_manager.cpp`: **backoff exponencial 15 s → 30 s → 60 s
   (tope)** que se reinicia al conectar o en reconexión iniciada por el usuario, y se
   retira el recorte de espera de ~3 s que se hacía al perder el enlace (anulaba el
   espaciado). En regime estable la presión baja de ~4 a ~1 intento/min. Si el STA
   sigue sin ser imprescindible, valorar desactivarlo por completo.
4. **Seguir #18743 y los issues de `esp_hosted`** para un fix de IDF; al actualizar
   IDF, reevaluar #19369 (livelock de caché) antes de pasar a 6.x.
5. **Opcional —Instrumentación futura:** si se quiere mas evidencia la próxima vez,
   activar volcado también a UART/consola o subir la profundidad del coredump para
   incluir `.data`/`.bss` (permitiría leer `xYieldPending` y confirmar la firma de
   #18743 de forma directa).

---

## 7. Anexo — claves técnicas para reproducir el análisis

- **Partición coredump:** `0xFF0000`, 64 KB. Lectura:
  `python -m esptool --chip esp32p4 --port COM49 read_flash 0xFF0000 0x10000 coredump_p4.bin`.
- **Cabecera:** `core_dump_header_t` de 24 B; el ELF core empieza en el offset 24
  (`data_len=17412`, `chip_rev=100`).
- **Layout PRSTATUS RISC-V** (`esp_coredump/corefile/riscv.py`): `pr_cursig`@12,
  `pr_pid`@24 (= TCB), `regs`@72 (32 × u32). `regs[0]` = `mepc` (PC).
- **Layout `RvExcFrame`** (`riscv/rvruntime-frames.h`): `mepc`@0, `ra`@4, `sp`@8, `gp`@12,
  `tp`@16, `t0`@20…; PRSTATUS copia las primeras 128 B del marco.
- **Symbolización:** `.symtab` de `firmware.elf` (18.402 símbolos) +
  `riscv32-esp-elf-objdump -d --start-address=… --stop-address=…`.
- **Direcciones clave:** `esp_crosscore_int_send` = `0x4ff00fee`;
  `vPortExitCriticalMultiCore` = `0x4ff0a33c`; `vPortYield` = `0x4ff0a46c`;
  `reason_spinlock` = `0x4ff138d0`.
- **Scripts de análisis** (en el temp de la sesión, no commiteados):
  `parse_core_elf.py`, `parse_core_notes.py`, `analyze_coredump.py`,
  `find_loop_task.py`, `loop_regs.py`, `loop_stack_symbols.py`, `sym_bounds.py`,
  `check_13_frames.py`, `read_kernel_globals.py`.

---

*Informe generado durante la investigación forense paralela al port de UI LVGL
(PR #2). No modifica el código del firmware ni el layout NVS.*