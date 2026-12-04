# M2 · Wi‑Fi y reproducción por HTTP

## Enlace físico

El R800x arrancó con el Wi‑Fi desactivado. ADB `svc wifi enable` fue rechazado porque el UID shell carece de `CHANGE_WIFI_STATE`. Se activó la casilla mediante la actividad de Ajustes y eventos DPAD por ADB. El módulo cargado fue **`bcm4329.ko`**, en la interfaz **`eth0`**. Sony especifica **802.11 b/g/n en 2,4 GHz**. El valor de 72 Mbps mostrado mientras escaneaba no representaba un enlace. Una vez asociado, el aparato siguió reportando **72 Mbps**, con señal **−51 a −52 dBm**. El enlace obtuvo IP. La red oculta se introdujo desde un cuadro local en la Mac con contraseña oculta. El informe omite identificadores de red. [Especificaciones Sony](https://www-support-downloads.sonymobile.com/r800/whitepaper_EN_r800_xperia_play.pdf)

## Método de HTTP

La Mac sirvió solo los dos archivos sintéticos en la interfaz de la ruta al Xperia, con acceso limitado a ambos equipos y soporte de peticiones Range. El primer GET se limitó a 700 000 bytes/s a propósito. Se comparó la emisión del último byte desde el servidor con el inicio VIDC, detectado por lecturas ADB periódicas de dmesg. Si VIDC arranca antes de que el servidor termine de emitir el archivo, la sesión demuestra reproducción progresiva. Se trata de MP4 estáticos con tamaño conocido y el índice al principio. Un flujo continuo de fuente abierta, HLS y un stream interactivo son pruebas distintas. El inicio VIDC no cuantifica cuándo se enciende el primer píxel ni el retardo de extremo a extremo.

## Resultados

**ICMP en LAN:** 45 enviados y 45 recibidos en tres series de 15; 0 % de pérdida en esta muestra. Mínimos ~2,1–2,2 ms; medias 6,4 / 11,1 / 25,3 ms; máximos 56,4 / 85,2 / 108,3 ms. Las desviaciones típicas fueron 13,4 / 20,7 / 35,4 ms. El enlace se mantuvo asociado durante las pruebas, con picos relevantes para juegos. Sin medición prolongada ni control de interferencia.

| Pase por HTTP | Comportamiento observado | VIDC desde la orden de apertura | Sesión VIDC |
|---|---|---:|---:|
| 480p30, salida limitada | Recibió el MP4 completo en 5,85 s de envío desde la primera cabecera. El driver arrancó antes del último byte. Hubo otro GET y la sesión VIDC fue corta. | ≤1,76 s | 5,86 s |
| 480p60, primer intento | Se observó un GET y arranque de VIDC, pero la sesión terminó pronto. Este pase siguió al anterior mientras todavía había una petición adicional del 30p. | ≤3,01 s | 2,11 s |
| 480p30, repetición limitada | El servidor envió el MP4 completo y el kernel mostró apertura y parada sin confirmación START_DONE. | Sin arranque validado | — |
| 480p30, sin limitación | Envío completo de 3,91 MB en 1,19 s; la ventana de temporización se solapa con el arranque. | ≤1,95 s | 10,40 s |
| 480p60, sin limitación | Envío completo de 5,16 MB en 1,57 s; el driver ya había empezado antes del final del envío. | ≤1,52 s | 10,37 s |

Los tiempos a START_DONE son cotas superiores por polling desde la orden ADB, que incluye lanzamiento de la actividad, HTTP, preparación y espera de la sonda. En el primer pase 480p30, pasó aproximadamente 0,71 s desde la orden hasta la primera cabecera de respuesta, y el driver ya había iniciado en la comprobación a 1,76 s. El cuerpo completo terminó a 6,56 s desde la orden, por lo que el patrón es inequívocamente progresivo. En los dos pases sin límite el envío desde la Mac fue de unos **26 Mbps** por promedio bytes/tiempo, una estimación de transferencia HTTP corta y no de capacidad sostenida de Wi‑Fi. La Mac verificó Range 206 con 1 024 bytes; los GET del Xperia para estos archivos fueron completos, sin cabecera Range.

Los logs de OMX mostraron `OMX.qcom.video.decoder.avc` y el kernel confirmó actividad de `msm_vidc_dec`. Se observó un error MediaPlayer `(1,-1004)` en la secuencia de intentos. El inicio/parada del codec permite distinguir pases abreviados de sesiones que duraron lo esperado, pero no permitió diagnosticar pausas visibles o certificar continuidad cuadro a cuadro. El iPhone no estaba disponible para filmar esta sesión. Temperatura de batería observada de 42 a 44 °C; se terminaron las pruebas breves al concluir el contraste. Audio, fuente continua y latencia interactiva siguen pendientes.

Se detuvieron los servidores, se olvidó únicamente la red agregada para M2, se verificó Wi‑Fi desactivado y se eliminaron los dos clips y sus directorios temporales en ambos equipos.

[Primer pase](VALIDATION.md) · [Repetición con límite](VALIDATION.md) · [Pases sin límite](VALIDATION.md)

## M8.1 — Hidden network recovery / Recuperación de red oculta

On the stock R800x, Wi-Fi was enabled while the saved hidden WPA2-PSK profile was disabled. The Wi-Fi service reported `hiddenSSID=true` and the firmware maps it to the supplicant's `scan_ssid` setting. The Settings dialog only offers Connect for a disconnected entry with a known signal level. An out-of-scan-range saved entry therefore lacks Connect. The disabled profile left the supplicant scanning without association or DHCP.

The existing profile was enabled and saved through Android's Wi-Fi API using a temporary signed diagnostic build. The saved key was reused. After toggling Wi-Fi off and back on, the phone re-associated and obtained an IPv4 lease automatically. The connection used channel 4 (2427 MHz), with CCMP for unicast and TKIP for group traffic. The original M8.1 build was restored for the Sunshine test.

En el R800x original, el Wi-Fi estaba activo, pero el perfil oculto WPA2-PSK estaba deshabilitado. El firmware traduce `hiddenSSID` al parámetro `scan_ssid`. Ajustes omite **Conectar** cuando no conoce el nivel de señal de la entrada. El dispositivo escaneaba sin llegar a asociarse ni solicitar DHCP.

Se habilitó y guardó el mismo perfil con la API Wi-Fi de Android mediante una compilación temporal firmada. Se reutilizó la clave guardada. Al apagar y encender el Wi-Fi, el teléfono volvió a asociarse y obtuvo IPv4 automáticamente en el canal 4 (2427 MHz), con CCMP para tráfico unicast y TKIP para tráfico de grupo. Se restauró la APK M8.1 para probar Sunshine.
