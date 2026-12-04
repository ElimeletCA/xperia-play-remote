# Estado de la unidad

## Acceso durante la sesión

En el primer diagnóstico, macOS enumeró solo los concentradores y periféricos. En la segunda sesión del 3 de diciembre, a las 20:52 AST, macOS registró el Xperia como `0fce:215b` y ADB devolvió un dispositivo en estado `device`. La shell responde como `uid=2000(shell)`. Fastboot devolvió cero filas en el modo Android actual. La causa de la ausencia inicial de enumeración quedó indeterminada. [Registro USB](diagnostics/usb-adb-fastboot.txt) · [Lecturas de Android](diagnostics/android-adb.txt)

| Área | Resultado |
|---|---|
| Variante y placa | Sony Ericsson Xperia Play **R800x**, placa de kernel `zeus`. La revisión reportada por `/proc/cpuinfo` es `000b`. |
| Firmware, kernel y ABI | Android **2.3.3**, API 10, compilación **3.0.1.E.0.88**, kernel **2.6.32.9-perf**. ARMv7, ABI primaria `armeabi-v7a`, secundaria `armeabi`. Extensiones VFP y NEON observadas. |
| Bootloader | Desconocido. `ro.bootloader=unknown` y las propiedades de bloqueo consultadas están vacías. Fastboot quedó en modo de enumeración desde la Mac. |
| Root y recovery | `/system/xbin/su` existe con propietario root y bit setuid. El shell ADB es de usuario normal. La autorización efectiva de `su` y el recovery siguen sin comprobarse. |
| Particiones internas | MTD/YAFFS2. El kernel expone `system`, `appslog`, `cache` y `userdata`. `df` muestra 213 MiB libres en `/data`, 171 MiB en `/system` y 223 MiB en `/cache`. |
| microSD | El kernel reconoce el medio como SD. Montada en FAT en `/mnt/sdcard`, con aproximadamente 14 GiB libres y 34 MiB usados según `df`. Integridad y fiabilidad pendientes. |
| Batería | Presente y cargando vía USB. Lectura puntual de 30 %, 3,793 V y 35,0 °C. Salud y capacidad efectiva pendientes. |
| RAM total y disponible | `MemTotal` 410 576 KiB (401 MiB visibles), `MemFree` 132 952 KiB (130 MiB libres), 105 MiB de caché y 7,5 MiB de buffers. El kernel carece de `MemAvailable` en esta lectura. |
| Conectividad | Datos y alimentación por USB verificados. Wi‑Fi desactivado durante la consulta. Rendimiento de LAN y Bluetooth pendientes. |
| Multimedia | Bibliotecas Qualcomm y nodos VIDC de codificación y decodificación presentes. Se verificó el nombre de componente `OMX.qcom.video.decoder.avc` en la biblioteca de la unidad. La reproducción local confirmó uso del driver VIDC en seis perfiles. Cadencia efectiva y latencia interactiva pendientes. [Banco multimedia](MEDIA_BENCHMARK.md) |
| Táctil y mando | Nodos distintos para frontal Cypress, pads Synaptics y teclado de juego. El propietario reportó la avería del frontal. Verificados la cruceta, los cuatro botones de acción, Start/Select, L/R, el deslizador y ambos pads a la vez. El táctil frontal no emitió eventos durante las capturas. [Resultados físicos](HARDWARE_AUDIT.md#resultados-físicos-del-r800x) |

## Opciones si se pierde el acceso

1. Usar un cable micro-USB cuya transferencia de datos se haya comprobado con otro dispositivo, y probar otro puerto o el PC Windows ya disponible. Con la Mac desbloqueada, confirmar visualmente si aparece una solicitud de conexión de accesorios. Comprobar si hay LED e imagen al despertar la pantalla. Si el modelo se ve en una etiqueta accesible o en Ajustes, anotar solo el código R800…, sin fotos de etiquetas.
2. Si macOS enumera un dispositivo Sony, mirar las interfaces. MTP y almacenamiento masivo sirven para detectar presencia y, según el modo, leer archivos concretos. Evitar montar en escritura o iniciar importación automática. Si aparece ADB, diferenciar `device`, `offline` y `unauthorized`. La depuración USB y, en Android 4.2.2 o posterior, el cuadro de clave RSA son condiciones distintas. Aprobar el host o activar la depuración requiere autorización del propietario. [ADB](https://developer.android.com/tools/adb)
3. Con LCD visible, validar si la cruceta y el botón central permiten mover el foco. Menús, bloqueo y diálogos pueden seguir requiriendo un puntero. Si hay un adaptador OTG y ratón ya disponibles, probar primero solo movimiento, sujeto a soporte del firmware y con autorización antes de cambiar ajustes. Sony anuncia OTG en el white paper, pero la compatibilidad HID de esta unidad queda por probar. El modo `scrcpy --otg` es HID mediante AOA2 y requiere enumeración y soporte del firmware. Carece de vídeo. [White paper Sony](https://www-support-downloads.sonymobile.com/r800/whitepaper_EN_r800_xperia_play.pdf) · [Modo OTG](https://github.com/Genymobile/scrcpy/blob/master/doc/otg.md)
4. Con ADB operativo, consultar la ayuda de `input`. En Gingerbread esperar inicialmente teclas y texto. `tap` y `swipe` dependen de la versión. Usar una pulsación DPAD en una pantalla conocida mediante `input keyevent 20` para probar foco, con el propietario viendo la pantalla. No usar la inyección para desbloqueo ni para autorizar cambios. Para ver el LCD, probar una captura solo si se confirma que se está mostrando una pantalla sin datos personales. El servicio framebuffer histórico de ADB/DDMS y AndroidScreencast son candidatos lentos. Scrcpy normal exige API 21, incluso en su versión 1.0. Su funcionamiento implica cargar un servidor temporal en el teléfono. [AndroidScreencast](https://github.com/xSAVIKx/AndroidScreencast) · [scrcpy v1.0](https://github.com/Genymobile/scrcpy/blob/v1.0/README.md)

Sin depuración, un ADB moderno, MTP o instalar un controlador en la Mac no pueden habilitar una shell por sí solos. El ADB por red solo sería alternativa si ya estuviera activo y autorizado. Entrada por OTG, controles físicos y transferencia de archivos son rutas parciales.

## Pruebas de lectura listas para una sesión con ADB

| Objetivo | Consulta prevista | Límite de interpretación |
|---|---|---|
| Modelo, firmware y ABI | `getprop` por clave exacta: `ro.product.model`, `ro.product.device`, `ro.hardware`, `ro.build.version.release`, `ro.build.version.sdk`, `ro.build.display.id`, `ro.product.cpu.abi` y `ro.product.cpu.abi2`. Buscar una propiedad de revisión solo si existe en ese build. | Una ROM puede alterar las propiedades. Evitar volcado completo y propiedades de serie. |
| Kernel, extensiones, RAM y carga | `uname -r`, campos Processor/Features de `/proc/cpuinfo`, `cat /proc/meminfo`, `cat /proc/loadavg`. Si existe, extraer solo resumen de `dumpsys meminfo`. | En kernels antiguos puede faltar MemAvailable. Informar MemFree, Buffers y Cached sin confundirlos con RAM total ni libre real. |
| Particiones, almacenamiento y microSD | `cat /proc/partitions`, `cat /proc/mtd` si existe, `df` y filtros de `/proc/mounts`; revisar datos agregados de dispositivo extraíble en sysfs si el kernel los expone. | Sin volcado de bloques, montaje, reparación ni verificación de superficie. |
| Batería | `dumpsys battery` y campos concretos de `/sys/class/power_supply/` si existen. | Porcentaje, temperatura, voltaje y carga son telemetría instantánea. Autonomía y capacidad efectiva requieren otra prueba. |
| Identidad del shell y arranque | `id`, existencia de `su` en ubicaciones conocidas, propiedades específicas como `ro.boot.flash.locked` o `ro.boot.verifiedbootstate` si existen. | Ausencia de propiedades esperable en equipos antiguos. No iniciar `su` ni cambiar el modo de arranque. |
| Entradas | `cat /proc/bus/input/devices`, `getevent -p` o `getevent -lp` según build, y captura breve de cada nodo pertinente. | Guardar solo tipo, código y valor durante la prueba. No capturar cuando se introduce un PIN. |
| Codecs y conectividad | Leer `/system/etc/media_codecs.xml` y `/system/etc/media_profiles.xml` si existen, listar nombres de componentes OMX, filtrar localmente logs por codec y estado de interfaz. | Los archivos pueden faltar en Gingerbread. Un componente anunciado no demuestra que el vídeo vaya por hardware ni a tiempo. Omitir SSID, MAC, IP y logs completos. |

Se ejecutaron en la segunda sesión las lecturas que exponen el firmware y el kernel actuales. Para medir estabilidad y consumo sostenido, repetir la línea base durante una reproducción autorizada.

**M3.** Wi‑Fi asociado a la red local autorizada y Xperia Remote 0.1 instalada. Firmware original 3.0.1.E.0.88 conservado. [Banco de streaming](STREAMING_METRICS.md)
