# M3 · Métricas de Xperia Remote

3 de diciembre de 2026, AST. Xperia Play R800x, Android 2.3.3, compilación 3.0.1.E.0.88. APK propia instalada con UID de aplicación normal. MP4 por HTTP y RTSP sobre Wi‑Fi real. En los ensayos RTSP, FFmpeg produjo H.264 Constrained Baseline/YUV420p con una referencia, sin B-frames, GOP de un segundo y audio AAC silencioso. MediaMTX entregó RTP/UDP y la APK reprodujo mediante MediaPlayer con un SurfaceView horizontal.

| Wi‑Fi, fuente | OMX seleccionado | Preparación desde la app | Apertura VIDC a START_DONE | Posición máxima del reloj | Cuadros codificados en Mac |
|---|---|---:|---:|---:|---:|
| MP4 360p30, 10 s | Qualcomm AVC | 0,785 s | 137 ms | 9,967 s y fin | 300 en el archivo |
| RTSP 360p30 vivo | Qualcomm AVC | 10,435 s | 122 ms | 18,633 s | 1 004 |
| RTSP 480p30 vivo | Qualcomm AVC | 10,790 s | 134 ms | 18,600 s | 958 |
| RTSP 480p60 vivo | Qualcomm AVC | 10,723 s | 136 ms | 16,283 s | 1 954 |

Los cuadros del servidor cubren toda su ventana de codificación, incluidos inicio y cierre. No equivalen a cuadros recibidos, decodificados ni presentados. Los tres perfiles de RTSP abrieron VIDC, reportaron el tamaño esperado, hicieron avanzar el reloj de reproducción y mantuvieron la ventana del Xperia en SurfaceFlinger. Se detuvieron intencionalmente desde el host tras la ventana de muestreo. La batería reportó 40 °C en los cuatro pases Wi‑Fi. [MP4](diagnostics/m3-wifi-mp4.json) · [360p30](diagnostics/m3-wifi-rtsp-360p30.json) · [480p30](diagnostics/m3-wifi-rtsp-480p30.json) · [480p60](diagnostics/m3-wifi-rtsp-480p60.json)

El RTSP arrancó lentamente por una espera en el cliente. En los tres perfiles, PLAY fue aceptado pronto y el log de Stagefright indicó unos diez segundos después que ya había RTP pero faltaba establecer el tiempo del flujo. Pasó entonces a timestamps sintéticos y abrió VIDC. Este patrón distingue la espera de sincronización RTSP/RTCP del coste de abrir el decodificador. La prueba no aisló qué paquete de sincronización faltó. Los 10–11 s son tiempo de preparación, y ni esa cifra ni los milisegundos del driver representan latencia de vídeo extremo a extremo. [Implementación Gingerbread de MyHandler](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/media/libstagefright/rtsp/MyHandler.h)

## Instrumentación y límites

| Señal | Medición disponible |
|---|---|
| Transporte | Mac registra tipo de conexión, entregas HTTP y frames producidos por FFmpeg. En el puente USB se midieron bytes HTTP, incluidos encabezados. El callback de MediaPlayer reporta porcentaje de buffering sin profundidad en cuadros. |
| Entrada y salida del decoder | OMXCodec registró asignación de buffers y el driver confirmó arranque. API 10 no dio un contador de access units recibidas, enviadas al decoder, decodificadas, descartadas o enviadas a la superficie por cuadro. |
| Presentación | SurfaceFlinger mostró la ventana de la app. No se observaron estadísticas de cadencia de vídeo por capa. `0.022676 ms por frame` y `162 ms` en `dumpsys media.player` se refieren al AudioTrack de 44,1 kHz. [Dump de audio](diagnostics/m3-dump-metrics.txt) |
| Reloj | Timestamps monotónicos en preparación, comienzo, fin y muestras de posición de MediaPlayer. FPS efectivos y latencia de presentación siguen sin confirmarse. |

CPU de cada proceso se calculó como sus ticks divididos por los ticks totales del núcleo en una ventana corta, entre aproximadamente 14 y 23 s para RTSP. RSS máximo de esa ventana se indica en páginas, sin sumar memoria de driver. La interfaz normal tuvo CPU por debajo de la resolución de la muestra durante reproducción; el sondeo nativo de pads es otra carga.

| Pase | CPU mediaserver | RSS app, páginas | RSS mediaserver, páginas | MemFree mínima, MiB |
|---|---:|---:|---:|---:|
| MP4 360p30 | 3,2 % | 6 506 | 1 889 | 137 |
| RTSP 360p30 | 8,6 % | 6 545 | 2 001 | 137 |
| RTSP 480p30 | 22,4 % | 6 565 | 2 422 | 139 |
| RTSP 480p60 | 18,5 % | 6 590 | 3 329 | 135 |

La diferencia entre 480p30 y 480p60 en estas ventanas no establece un orden de coste por cuadro. No se conoce cuántos cuadros procesó el decoder ni cuántos se perdieron entre RTP y pantalla.

## Red y alternativas ensayadas

En las cuatro fuentes Wi‑Fi, 64/64 sondas ICMP respondieron. En ventanas previas a abrir cada fuente, los máximos por grupo de ocho variaron de 27,8 a 93,7 ms. Durante las ventanas de la actividad, los máximos variaron de 2,9 a 37,1 ms. La señal se mantuvo aproximadamente entre −57 y −59 dBm; se observaron enlaces de 52–72 Mbps. La pantalla estaba encendida en las muestras de la app. El patrón de picos al estar inactivo es compatible con ahorro de energía o planificación del sistema; la prueba no aisló suspensión, interferencia, CPU ni el comportamiento exacto de Broadcom. El caso del panel nativo mostró carga de `lidswitchd` durante un ANR, de modo que la carga de fondo merece medirse por separado. Buffering y sincronización sí aparecen en la ruta multimedia, pero no explican por sí solos un RTT ICMP alto. No se alteraron parámetros avanzados.

Antes de conectar Wi‑Fi, el MP4 terminó por puente ADB/USB. MPEG‑TS HTTP abierto devolvió error MediaPlayer con este firmware, y HLS no llegó a abrir el decoder por ese puente. RTSP por USB llegó a PLAY pero negoció RTP/UDP, que no cruza el puente TCP de diagnóstico. RTSP directo sobre Wi‑Fi resolvió el transporte y activó VIDC en los tres perfiles. [USB MP4](diagnostics/m3-mp4.json) · [TS](diagnostics/m3-ts-360p30.json) · [HLS](diagnostics/m3-hls-360p30.json) · [RTSP/USB](diagnostics/m3-rtsp-tcp-360p30.json)

La red WPA2 quedó guardada y activa con autorización. Se quitó la variante temporal de aprovisionamiento al instalar de nuevo la APK normal, cuyo permiso de aplicación verificado es INTERNET. Los servidores y túneles de diagnóstico se detuvieron. El teléfono conserva Xperia Remote.
