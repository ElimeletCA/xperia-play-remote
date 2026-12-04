# Streaming de videojuegos por LAN

## Forza Horizon 5

La RX 6800 admite codificación H.264 por hardware y Sunshine usa AMD AMF en Windows. Forza se ejecutaría en el PC y acepta mando Xbox. La GPU y los 64 GB de RAM reportados dan margen para ensayar, aunque el CPU, el rendimiento efectivo del juego y la coexistencia entre render y captura siguen sin medirse. El Xperia solo recibiría vídeo/audio y devolvería el estado de los mandos. La jugabilidad depende de que su firmware pueda decodificar con poca cola, de una red de 2.4 GHz estable y de recuperar entradas proporcionales para conducir. **Viabilidad documental del servidor: alta. Viabilidad del cliente Xperia y de Forza: condicional y sin prueba física.** [AMD](https://www.amd.com/en/products/graphics/radeon-for-creators/video-editing.html) · [Sunshine](https://docs.lizardbyte.dev/projects/sunshine/master/index.html) · [Forza](https://forza.net/news/forza-horizon-5-pc-specs/)

## Compatibilidad de la unidad identificada

ADB confirmó **R800x, Android 2.3.3 (API 10)** y `armeabi-v7a`. Esta combinación queda por debajo de la API mínima de Moonlight v12.1, v12.2 y el Limelight histórico revisado. Están presentes `libOmxVdec.so`, `libstagefrighthw.so` y `/dev/msm_vidc_dec`, y se identificó `OMX.qcom.video.decoder.avc` dentro de las bibliotecas. La prioridad pasa a un clip en el reproductor existente, con autorización para copiarlo, antes de invertir en un cliente. El Wi‑Fi está desactivado en la unidad. La prueba de LAN depende de autorización para activarlo y conectarlo. [Diagnóstico ADB](diagnostics/android-adb.txt)

La captura física confirmó dos contactos simultáneos en el mando. Esto permite ensayar dirección y aceleración proporcionales por software. Los hombros L/R emiten pulsaciones digitales. [Captura de entradas](diagnostics/entradas-adb.txt)

## Arquitectura recomendada

```text
Forza → captura Windows → Sunshine / AMF H.264 → LAN → Xperia / decodificador Qualcomm → LCD
Audio Windows → Sunshine / Opus → LAN → Opus / PCM → AudioTrack → altavoces
Cruceta + botones + pads → cliente Xperia → LAN → Sunshine → mando Xbox virtual → Forza
```

Mantener el Android encontrado durante la prueba. Usar la red local con el Xperia cerca del AP y el PC por cable si ya hay Ethernet, o por una banda distinta si está disponible. Configurar el perfil de prueba en H.264, SDR, 8 bits, YUV 4:2:0 y estéreo. Empezar con un solo enlace directo y sin VPS. El cliente enviaría estados del mando y liberaría todos los ejes al perder foco o conexión. Preferir Xbox 360/XInput en la prueba inicial. Las versiones recientes de Sunshine documentan Virtual HID Driver y la opción ViGEmBus para x360/DS4. El primero puede requerir licencia para todas sus funciones y ViGEmBus está archivado. Validar el backend de la versión instalada y que Windows y Forza vean un solo mando. [Sunshine, configuración](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html) · [Sunshine, Windows](https://docs.lizardbyte.dev/projects/sunshine/v2026.914.233613/md_docs_2getting__started.html) · [ViGEmBus](https://github.com/nefarius/ViGEmBus)

## Servidores

| Opción | Evaluación práctica |
|---|---|
| Sunshine | Preferido. Código abierto, AMF, clientes Moonlight, configuración de mando y registro del backend. Medir primero con Moonlight en la Mac para aislar captura, juego y codificación. |
| Steam Remote Play | Referencia práctica si Forza se abre correctamente desde Steam o su acceso directo, según edición. Steam Link actual pide Android 5.0 o posterior. Backend propietario de Valve y sin vía clara para integrar el touchpad Sony en el cliente cerrado. |
| Apollo | Fork abierto de Sunshine, con pantalla virtual como argumento si la captura de pantalla del PC llega a ser un problema. Añade una variable al probar negociación y no resuelve el decodificador del Xperia. |
| FFmpeg/AMF más servidor propio | Solo para una prueba de vídeo si Sunshine no genera un bitstream aceptado por el codec. Es sencillo generar archivos y clips de referencia. Desarrollar captura, difusión en tiempo real, recuperación de pérdida, audio, pairing y mando juntos quedaría para después de aislar un fallo concreto. |

[Valve](https://help.steampowered.com/en/faqs/view/7112-CD02-7B57-59F8) · [Apollo](https://github.com/ClassicOldSong/Apollo) · [AMD, FFmpeg y AMF](https://github.com/GPUOpen-LibrariesAndSDKs/AMF/wiki/FFmpeg-and-AMF-HW-Acceleration)

## Clientes y toolchains

| Opción | Evidencia y uso |
|---|---|
| Moonlight Android v12.2 | API mínima 21 (Android 5.0), tanto Java como JNI. El tag usa SDK 37, NDK r29 y Gradle/AGP con compilación nativa vía ndk-build. El APK nonRoot oficial contiene `lib/armeabi-v7a/`, comprobado en la Mac. Si el teléfono tiene API 21+, comprobar que el OMX de Qualcomm abra el formato. Candidato preferido para una prueba en un Android compatible. |
| Moonlight Android v12.1, v12.0, v10.10 y v10.9 | Los tags revisados fijan API 16 tanto en Gradle como en JNI. v12.1 usa SDK 34 y NDK r23.2 y añade cifrado completo con Sunshine. El APK nonRoot de v12.1 contiene ARMv7. Para Android 4.1–4.4 comprobar v12.1 primero. Abrir una sesión actual sigue siendo una prueba de integración. Releases antiguas dependen de un Android y un cliente sin soporte actual. |
| Limelight v2.5.3.1 | El manifiesto tiene mínimo API 16 y Application.mk incluye `armeabi-v7a`. Históricamente orientado a GeForce Experience. Sin evidencia de pairing, RTSP, audio y mando con Sunshine actual en Zeus. Valor principalmente arqueológico. |
| Moonlight Embedded | Cliente C para Linux. Depende de su plataforma de vídeo/salida y de bibliotecas como FFmpeg, libevdev/udev, Opus, ALSA y las de red/criptografía según build. Una compilación ARMv7 no proporciona acceso al OMX del Android de Sony ni un backend de pantalla adecuado. Considerarlo solo tras un arranque Linux documentado con vídeo funcional. |
| Cliente nativo reducido | Si se confirma Gingerbread (API 9/10), probar primero el reproductor del firmware con un clip local y luego con RTSP en el reproductor existente, si lo admite. Para un experimento de baja latencia conservar la superficie Android y usar `NativeActivity`/JNI para entradas, con `moonlight-common-c` como referencia. El protocolo moderno puede requerir backport de bibliotecas de criptografía, red y Opus. Validar un NDK histórico que genere ARMv7 contra API 9/10, por ejemplo r10e como candidato, en un entorno Linux compatible. Las APIs privadas de Stagefright/OMX requieren validación por build. |
| FFmpeg, GStreamer y otros | FFmpeg es útil para generar/inspeccionar vectores y comparar software. libavcodec/libavformat no activan por sí mismos VIDC. Los backends MediaCodec de FFmpeg/GStreamer exigen APIs y un plugin disponibles. VLC/RTSP puede servir de control audiovisual si ya existe un cliente compatible. Parsec y Steam Link modernos no solucionan Gingerbread ni el mapeo Sony. |

Para auditar ARMv7, inspeccionar el APK específico y sus dependencias nativas antes de instalar. Un SDK mínimo aceptado indica posibilidad de carga de la aplicación. Las APIs históricas dependen de `MediaCodec` (desde API 16) o, antes de API 16, de reproducción pública mediante `MediaPlayer` y del comportamiento de Stagefright. En Android antiguo OpenMAX IL describe el contrato con el componente del fabricante, pero queda por identificar cómo abrir `OMX.qcom…`, alimentar unidades de acceso con marcas de tiempo y presentar a una superficie sin copia y con buffering acotado en ese firmware. Medir la alternativa de CPU a 240p como control. El Scorpion mononúcleo hace arriesgado basar la solución en decodificación por software. [MediaCodec](https://developer.android.com/reference/android/media/MediaCodec) · [AOSP media](https://source.android.com/docs/core/media) · [ABI NDK](https://developer.android.com/ndk/guides/abis) · [Gradle v12.2](https://github.com/moonlight-stream/moonlight-android/blob/v12.2/app/build.gradle) · [Gradle v12.1](https://github.com/moonlight-stream/moonlight-android/blob/v12.1/app/build.gradle) · [Manifiesto Limelight](https://github.com/moonlight-stream/moonlight-android/blob/v2.5.3.1/AndroidManifest.xml)

### Compatibilidad con Sunshine actual

El emparejamiento y la sesión deben comprobarse por par exacto de versiones y firmware. El cliente v12.1 documenta funciones con Sunshine y los clientes modernos forman parte de su arquitectura soportada. Eso no permite dar por hecho que una versión Limelight de 2014–2015 funcione. Probar, en orden, descubrimiento o IP manual, pairing TLS/PIN, lista de aplicaciones, negociación RTSP, secuencias H.264 y recuperación tras perder un paquete, audio estéreo, y mando x360 con reconexión. Registrar en qué paso falla. Si una política del servidor exige modos de cifrado que el cliente no negocia, primero probar un cliente más reciente compatible. Mantener el Android legado en una LAN de confianza y sin exponer el servicio a Internet. [Releases de Moonlight](https://github.com/moonlight-stream/moonlight-android/releases) · [Sunshine, modos de cifrado](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html)

## Perfiles de vídeo y límites

El XML de LegacyXperia CM13 para la familia MSM7x30 anuncia el decoder `OMX.qcom.video.decoder.avc` y el encoder `OMX.qcom.video.encoder.avc`. El primero requiere asignación en ambos puertos y declara reproducción adaptativa. El XML de perfiles declara hasta 1280 × 720, 30 FPS y 10 Mbps en **codificación** AVC. Es un techo anunciado por una configuración común, y la wiki del propio proyecto indica grabación efectiva de 864 × 480 en ese port. Para **decodificación** necesitamos registrar qué componente selecciona el cliente en la unidad real. [Codecs CM13](https://github.com/LegacyXperia/android_device_semc_msm7x30-common/blob/2105d3d01d4d/rootdir/system/etc/media_codecs.xml) · [Perfiles CM13](https://github.com/LegacyXperia/android_device_semc_msm7x30-common/blob/2105d3d01d4d/rootdir/system/etc/media_profiles.xml) · [Estado Marshmallow](https://github.com/LegacyXperia/local_manifests/wiki/Marshmallow-status)

El white paper anuncia High Profile Level 3.1 para archivos. Los techos normativos de 3.1 son 3 600 macrobloques por cuadro y 108 000 por segundo. La carga se calculó con `ceil(ancho/16) × ceil(alto/16) × FPS` para vídeo progresivo. Estos números no representan velocidad real del decodificador, tolerancia a pérdidas, cantidad de referencias ni latencia. [Sony](https://www-support-downloads.sonymobile.com/r800/whitepaper_EN_r800_xperia_play.pdf#page=17) · [ITU-T H.264, anexo A](https://www.itu.int/rec/T-REC-H.264)

| Resolución | FPS | Mbps de vídeo | Macrobloques/s | Evaluación previa a prueba |
|---|---:|---:|---:|---|
| 426 × 240 | 30 | 0,5–1 | 12 150 | Perfil de diagnóstico y contingencia. HUD y tráfico lejano difíciles de leer. |
| 640 × 360 | 30 | 1–2 | 27 600 | Primer perfil jugable que merece ensayo. Subir bitrate dentro del rango si el movimiento comprime mal. |
| 854 × 480 | 30 | 2–4 | 48 600 | Objetivo con pantalla nativa. Verificar 854 visible con ancho codificado alineado y crop correcto. Probar 848 × 480 como diagnóstico si el cliente/encoder rechaza 854. |
| 854 × 480 | 60 | 3–6 | 97 200 | Dentro del techo de tasa de nivel 3.1. Experimental por ritmo de decodificación, jitter, pantalla y colas de presentación. |
| 1280 × 720 | 30 | 4–6 | 108 000 | En el límite de Level 3.1. Coste de escalado y más memoria para una pantalla 480p. Ensayar solo si 480p queda estable y aporta una mejora concreta. |
| 1280 × 720 | 60 | Experimental | 216 000 | Exige al menos Level 3.2 por tasa. Supera el techo anunciado. Prioridad muy baja. |

Para aislar el decoder, usar clips con Constrained Baseline, sin B-frames, una referencia y bajo buffering. Probar Main/High posteriormente si el componente real lo acepta. Inspeccionar SPS, PPS, perfil, nivel, intervalo IDR y crop del bitstream real. Sunshine y AMF pueden escoger sus propios parámetros, por lo que los clips de control y el stream deben medirse aparte. Los arrays de Moonlight v12.1 y v12.2 incluyen 640 × 360, 854 × 480 y 1280 × 720, y permiten seleccionar 30 o 60 FPS según el dispositivo. 426 × 240 se reserva para clips diagnósticos o un cliente con resolución configurable. [Presets v12.1](https://github.com/moonlight-stream/moonlight-android/blob/v12.1/app/src/main/res/values/arrays.xml) · [Presets v12.2](https://github.com/moonlight-stream/moonlight-android/blob/v12.2/app/src/main/res/values/arrays.xml)

## Latencia, RAM, red y audio

- Cuadro a 30 FPS: 33,3 ms. A 60 FPS: 16,7 ms. Un cuadro en una cola afecta directamente a los tiempos de reacción. Medir la respuesta botón a fotón con una cámara que ya se tenga, encuadrando pulgar y LCD. Registrar también FPS entregados, p50/p95, pérdidas visibles, tiempos del decoder y cuadros descartados. El RTT de red por sí solo no mide la respuesta.
- Presupuesto inicial de ingeniería, sin medición: 20–45 ms entrada/juego/captura en PC, 3–15 ms encode, 3–20 ms en LAN favorable para control y vídeo y 20–75 ms entre recepción y luz en el LCD. Los extremos suman 46–155 ms. Usar como meta de ensayo para Forza p50 ≤100 ms y p95 ≤150 ms, sin tirones repetidos y con la dirección progresiva. Medir sobre al menos 30 acciones y 10 minutos de escena con movimiento.
- Un buffer YUV420 a 480p y ancho de almacenamiento 864 cuesta unos 0,59 MiB sin padding adicional. A 720p cuesta 1,32 MiB. Seis buffers son unos 3,6 y 7,9 MiB, respectivamente, antes de GPU, superficies RGB, radio, runtime y audio. Como hipótesis de prueba, presupuestar 30–80 MiB de procesos y buffers del cliente, y comparar PSS/estado de memoria contra línea base. Algunos buffers de proveedor son memoria compartida o asignaciones fuera del PSS.
- El PHY de 72 Mbps en 2.4 GHz deja margen nominal. El objetivo es tener al menos el doble de capacidad útil sostenida del perfil de vídeo y jitter acotado cuando hay movimiento. Vigilar ráfagas, retransmisiones y contención. Empezar cerca del AP, sin cambiar ajustes del Xperia durante el diagnóstico inicial.
- Para audio, Opus estéreo a 48 kHz es el camino de Moonlight/Sunshine. En un cliente reducido, decodificar a PCM con buffer acotado en AudioTrack, medir underruns y deriva A/V. Primero altavoces o cable si ya hay auriculares. A2DP incorpora buffering adicional y debe medirse aparte.

## Conducción con el mando original

Mapear el pad izquierdo a LX con calibración por lado, zona muerta y retorno a cero. El pad derecho puede actuar como cámara o como dos zonas que producen LT y RT por desplazamiento desde un centro. Para acelerar y frenar simultáneamente, reservar un contacto por trigger solo si el seguimiento de contactos lo permite, o dedicar una función digital a un hombro. L/R por defecto son botones de hombro. Si el pad derecho falla, probar rampa configurable con L/R, liberación inmediata y freno prioritario. Una rampa temporal da valores intermedios aunque el botón solo mide pulsación. La cruceta con rampa es un modo de accesibilidad para pasear y probar, con menor precisión en curvas. La inclinación mediante el acelerómetro es una opción experimental. Verificar el recorrido de ejes primero en Windows y luego con el HUD/telemetría de Forza.

## Precedente OnLive

OnLive anunció soporte oficial del mando deslizante del Xperia Play el 22 de diciembre de 2011. Hay material de demostración y testimonios de la actualización 1.2, y al menos una prueba publicada reportó diferencias entre navegar con la cruceta y controlar un juego. Esto respalda que un cliente de streaming para esa generación se comercializó con integración Xperia. En las fuentes consultadas no apareció un SDK público reutilizable del cliente, su código, ni mediciones reproducibles en el Xperia de códec, frame pacing y latencia. Las cifras generales de OnLive y las demostraciones en tabletas carecen de equivalencia con esos datos. El servicio cerró en abril de 2015. Su valor es histórico y como referencia de interacción, sin dependencia técnica. [Comunicado reproducido por Engadget](https://www.engadget.com/2011-12-22-onlive-now-fully-support-the-xperia-play-virtual-thumbsticks-an.html) · [Demostración archivada](https://www.xperiablog.net/2011/12/23/onlive-brings-full-support-to-xperia-play-video/) · [Prueba contemporánea](https://www.pocketgamer.com/news/update-onlive-for-android-gets-full-xperia-play-control-support/) · [Escrito judicial sobre el cierre](https://www.courts.delaware.gov/supreme/oralarguments/download.aspx?id=3692#page=14)

## Decisión de desarrollo

Aplicación existente si el API, ARMv7, pairing y codec funcionan. Parche acotado a Moonlight si el vídeo ya va bien y falta adaptar entradas, resolución o presentación. Cliente mínimo si se confirma Gingerbread y la prueba local demuestra acceso a H.264 rápido, pero falta una API moderna. Linux dedicado solo como investigación independiente si hay un port de la placa y se demuestra acceso a pantalla, audio, Wi-Fi y vídeo acelerado. Sin ruta de vídeo usable a 360p30 o sin un control de dirección apropiado, el proyecto pasa a mando LAN o telemetría de Forza.

La prueba local confirmó VIDC en seis clips Baseline. 720p60 inicializa, pero su sesión duró 12,12 s para un clip de 10 s. Priorizar 360p30 y 480p30 para medir cadencia real e iniciar pruebas por LAN. [Banco multimedia](MEDIA_BENCHMARK.md)

**M2.** El R800x con Android 2.3.3 se asoció a la LAN y usó VIDC al recibir MP4 por HTTP. La progresividad, la variabilidad medida y los fallos observados están en el [banco de red](NETWORK_BENCHMARK.md). El análisis de [cadencia física](DISPLAY_CADENCE.md) requiere la grabación y la [APK básica](CLIENT_ARCHITECTURE.md) sigue para una fase autorizada.

**M3.** La APK API 10 reprodujo MP4 por HTTP y RTP/UDP en vivo bajo RTSP a 360p30, 480p30 y 480p60 usando Qualcomm. Stagefright demoró unos diez segundos en arrancar los flujos por su sincronización RTP. [Métricas](STREAMING_METRICS.md)

**M4.** Por Wi‑Fi, el backend directo registró entregas de ~28–30 cuadros/s y 677–701 ms de AU a salida, incluido buffering. La entrada 480p60 se entregó a ~30 cuadros/s. El objetivo inmediato de escritorio remoto debe empezar en 360p30. [Mediciones](BACKEND_OMX_M4.md)
