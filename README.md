# Práctica 2 · Sistema tolerante a fallos con los dos núcleos del ESP32

Práctica de la asignatura **Sistemas Tolerantes a Fallos** (Universidad de Córdoba).

El sistema mide la temperatura con dos termistores y sigue funcionando aunque falle un sensor, el canal de comunicación o uno de los dos núcleos del ESP32.

> **Estado: en desarrollo.** La cadena de medida, el canal protegido y el inyector de fallos están escritos y compilan. El supervisor está a medias y falta `main.c`, así que todavía no se genera un firmware completo ni se ha probado en la placa. El detalle está en [Estado actual](#estado-actual).

## Índice

- [Objetivo](#objetivo)
- [Arquitectura](#arquitectura)
- [Partes del sistema](#partes-del-sistema)
- [Estados del sistema](#estados-del-sistema)
- [Hardware](#hardware)
- [Estructura del repositorio](#estructura-del-repositorio)
- [Compilar](#compilar)
- [Parámetros principales](#parámetros-principales)
- [Estado actual](#estado-actual)

## Objetivo

Cuando al CORE1 dejan de llegarle datos buenos, puede haber tres causas:

1. falla un sensor;
2. algo altera el canal entre los núcleos;
3. se ha caído el CORE0.

El sistema tiene que **distinguir la causa**, porque la reacción correcta es distinta en cada caso. También se quiere comprobar qué protección del canal detecta cada tipo de ataque.

## Arquitectura

Cada núcleo tiene un papel:

- **CORE0, medida:** lee los sensores, los compara y envía el resultado.
- **CORE1, servicio:** valida lo que recibe, decide el estado y, más adelante, atenderá la web.

```mermaid
flowchart LR
    subgraph C0["CORE0 · medida"]
        S["task_sensor<br/>2 termistores"] --> K["task_checker<br/>DMR y plausibilidad"]
    end
    K -->|trama| M["task_mitm<br/>reenvía o ataca"]
    M -->|trama| V
    subgraph C1["CORE1 · servicio"]
        V["task_supervisor<br/>valida y decide"] -.-> W["monitor y web"]
    end
    C0 <-. latido mutuo .-> C1
```

Este es el diseño completo. En cada ciclo, cada 200 ms:

1. `task_sensor` lee los dos termistores.
2. `task_checker` comprueba si los valores son creíbles y coinciden, y crea una trama.
3. `task_mitm` la reenvía tal cual o la ataca, según el modo activo.
4. `task_supervisor` valida la trama y decide el estado.

Aparte, cada núcleo emite un latido cada 100 ms y vigila el del otro.

## Partes del sistema

### Medida (`task_sensor`, `therm`)

Lee los dos termistores NTC con el ADC y convierte la lectura a grados. Un temporizador marca el periodo; si se retrasa más de un 20 %, la placa se reinicia.

La tarea está preparada para tener **dos copias a la vez**, la normal y la de relevo. Por eso recibe el ADC ya creado, lo protege con un mutex y usa un semáforo propio en cada copia.

### Comparación de sensores (`task_checker`)

Aplica redundancia doble (**DMR**). Primero comprueba cada sensor por separado: que esté entre −10 y 90 °C y que no salte más de 3 °C entre muestras. Después compara:

| Situación | Resultado |
|---|---|
| Los dos son creíbles y difieren 1,5 °C o menos | Se usa la media |
| Los dos son creíbles pero difieren más | Dato no válido: no se sabe cuál falla |
| Solo uno es creíble | Se usa ese y se marca el fallo del otro |
| Ninguno es creíble | Dato no válido |

### Canal protegido (`channel`)

Cada medida viaja en una trama con número de secuencia, hora, núcleo de origen, temperaturas y diagnóstico de los sensores. Lleva estas protecciones:

| Protección | Qué detecta |
|---|---|
| CRC32 | Datos dañados |
| HMAC-SHA256, recortado a 8 bytes | Tramas falsificadas, aunque el CRC sea correcto |
| Número de secuencia | Tramas repetidas o perdidas |
| Marca de tiempo | Tramas con más de 400 ms |

CRC, HMAC y la comprobación de secuencia y tiempo se activan o desactivan en `config.h`, para comparar el sistema con y sin cada una.

La clave HMAC está escrita en el código porque es un experimento en una sola placa. En un sistema real no debería estar ahí.

### Inyector de fallos (`task_mitm`)

Es un «hombre en el medio» situado entre los dos núcleos. Tiene estos modos:

| Modo | Qué hace | Qué debería detectarlo |
|---|---|---|
| `MITM_OFF` | Reenvía sin tocar nada | – |
| `MITM_CORRUPT` | Invierte un bit al azar | CRC |
| `MITM_DROP` | Tira tramas (50 % por defecto) | Hueco en la secuencia |
| `MITM_DELAY` | Las retiene (600 ms por defecto) | Marca de tiempo |
| `MITM_REPLAY` | Repite una trama antigua | Número de secuencia |
| `MITM_FORGE_CRC` | Cambia la temperatura y recalcula el CRC | HMAC |
| `MITM_FORGE_RAW` | Cambia la temperatura sin tocar el CRC | CRC |

La última columna es lo previsto por diseño; falta comprobarlo con experimentos.

### Latido mutuo (`heartbeat`, `led`)

Un núcleo se da por caído si pasa 500 ms sin latir. Si el que cae es el CORE1, no hay supervisor ni web, así que el CORE0:

1. hace parpadear el LED de la placa;
2. a los 3 s suma uno a un contador guardado en memoria RTC, que sobrevive al reinicio;
3. reinicia la placa.

### Supervisor y relevo (`task_supervisor`, en desarrollo)

Se ejecutará en el CORE1. Validará cada trama, contará los errores por tipo y decidirá el estado. Si cae el CORE0, lanzará en el CORE1 una copia de `task_sensor` y `task_checker` para seguir midiendo, y la parará cuando el CORE0 vuelva.

## Estados del sistema

Los estados ya están definidos. La lógica que cambia de uno a otro es parte del supervisor y está pendiente.

| Estado | Cuándo |
|---|---|
| `INIT` | Arranque |
| `NORMAL` | Todo funciona |
| `SENSOR_DISAGREE` | Falla un sensor o no coinciden |
| `CHANNEL_ALERT` | Llegan varias tramas malas, pero el CORE0 sigue vivo |
| `CORE0_DOWN` | El CORE0 ha dejado de latir: entra el relevo |
| `SAFE_STOP` | Más de 2 s sin un dato fiable |

## Hardware

- Placa ESP32 (`esp32dev`)
- 2 termistores NTC de 10 kΩ (B = 3950)
- 2 resistencias de 10 kΩ, una por divisor de tensión

| Elemento | Lectura (ADC1) | Alimentación |
|---|---|---|
| Termistor 1 | Canal 6 · GPIO 34 | GPIO 25 |
| Termistor 2 | Canal 7 · GPIO 35 | GPIO 26 |
| LED de aviso | – | GPIO 2 |

## Estructura del repositorio

| Ruta | Contenido |
|---|---|
| `include/config.h` | Estados, pines, periodos, umbrales y argumentos de las tareas |
| `include/`, `src/` | Cabeceras y código de cada módulo |
| `src/main.c` | Arranque del sistema (pendiente) |
| `web/index.html` | Panel web (pendiente) |
| `pc/` | Scripts para lanzar experimentos y analizarlos (pendiente) |
| `platformio.ini` | Placa y versión de la plataforma |
| `sdkconfig.defaults` | Ajustes de ESP-IDF: tick de 1 ms y red en el CORE1 |

`system.h` y `system.c` son la biblioteca de máquinas de estados del Dr. Fernando León (Universidad de Córdoba), con licencia GPL v3 o posterior.

## Compilar

Hace falta [PlatformIO](https://platformio.org/). La primera vez descarga ESP-IDF.

```bash
pio run
```

**Ahora mismo este comando termina con el error `undefined reference to app_main`.** Es lo esperado: los módulos compilan, pero `main.c` está vacío. Cuando esté escrito, para cargar el programa y ver los mensajes:

```bash
pio run -t upload -t monitor
```

## Parámetros principales

Están todos en `include/config.h`.

| Constante | Valor | Significado |
|---|---|---|
| `SAMPLE_PERIOD_MS` | 200 | Tiempo entre medidas |
| `HB_PERIOD_MS` | 100 | Tiempo entre latidos |
| `HB_TIMEOUT_MS` | 500 | Sin latir este tiempo, núcleo caído |
| `FRAME_MAX_AGE_MS` | 400 | Antigüedad máxima de una trama |
| `ALERT_THRESHOLD` | 3 | Tramas malas para pasar a alerta |
| `DATA_TIMEOUT_MS` | 2000 | Sin dato fiable este tiempo, parada segura |
| `CORE1_DOWN_RESTART_MS` | 3000 | CORE1 caído este tiempo, reinicio |
| `DMR_MAX_DIFF_C` | 1,5 | Diferencia máxima entre sensores (°C) |

## Estado actual

**Escrito, compila y está pendiente de probar en la placa**

- [x] Lectura de los dos termistores
- [x] Comparación DMR y pruebas de plausibilidad
- [x] Canal con CRC, HMAC, secuencia y marca de tiempo
- [x] Inyector de fallos con seis ataques
- [x] Latido mutuo y reacción a la caída del CORE1
- [x] Control del LED de aviso

**Pendiente**

- [ ] Supervisor: diagnóstico, estados y relevo (empezado)
- [ ] `main.c`: creación de colas y tareas
- [ ] WiFi propio del ESP32
- [ ] Interrupciones lanzadas desde la web
- [ ] Servidor web, panel y monitor
- [ ] Campaña de experimentos y análisis de resultados
- [ ] Pruebas en la placa
