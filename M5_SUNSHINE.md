# M5 · Sunshine Desktop en el Xperia Play R800x

## Sesión autenticada

La laptop Windows con RTX 3050 respondió por GameStream y aceptó el emparejamiento con PIN. El cliente verificó el desafío SHA-256 y la firma RSA, fijó el certificado del host y obtuvo `Desktop` por HTTPS autenticado. `7.1.431.-1` es la versión que anuncia el protocolo GameStream. La versión del binario Sunshine y el encoder efectivo requieren el registro de Windows.

`sunshine.py` se ejecuta en la Mac y conserva el certificado y la clave de cliente en un directorio privado fuera del repositorio. Entrega los datos efímeros de inicio por ADB con un token de un solo uso. La Mac no participa en RTP, audio ni controles. En el Xperia, `moonlight-common-c` negocia la sesión, solicita cifrado para los canales que lo admiten y pasa las unidades H.264 al backend OMX por una cola de dos. Se probó `Desktop` a 640×360, 30 FPS solicitados, 1,5 Mbps, H.264 SDR. El cliente no ofrece HEVC, AV1 ni HDR y conserva la misma ruta con NVENC o AMF.

## Diagnóstico a 480p30

Flujo sintético H.264 con 120 cuadros y cadencia de 30 FPS enviado por Wi-Fi, con la misma secuencia para las tres variantes. La muestra central excluye 15 cuadros iniciales y 30 finales. Cada fila indica mínimo, mediana, p95, máximo y promedio en milisegundos. El origen es la AU completa ensamblada por la fuente local. El destino final es la devolución del `MediaBuffer` tras la entrega o descarte. El tiempo de espera del generador antes de ese origen queda fuera de la medición.

| Modo | AU completa → devolución | ETB → FBD | Cuadros decodificados / enviados |
|---|---:|---:|---:|
| Binder síncrono original | 575,29 · 761,35 · 761,84 · 765,14 · 748,63 | 455,50 · 640,56 · 641,82 · 644,20 · 627,92 | 120 / 120 |
| Sin renderizador | 252,14 · 639,16 · 736,51 · 736,88 · 618,28 | 251,71 · 600,13 · 619,72 · 634,19 · 563,61 | 120 / 0 |
| Renderizador asíncrono, un cuadro pendiente | 415,04 · 671,33 · 737,03 · 739,56 · 656,84 | 325,68 · 601,07 · 618,32 · 620,54 · 576,60 | 120 / 58 |

El mayor retraso se acumula entre `EmptyThisBuffer` y `FillBufferDone`. Llegaron a coexistir 19–20 AU enviadas sin su callback de salida. El puerto de entrada anunció 1 buffer mínimo y usó 4, y la salida anunció 13 y usó 15 a 480p30. Las devoluciones de entrada pueden preceder por mucho a la salida correspondiente. La instrumentación mide el intervalo completo a través de Binder y el componente. El tiempo de ejecución puro del silicio y el despacho interno de callbacks siguen sin medirse por separado.

En el modo síncrono, `ETB → EBD` tuvo 134,40 ms de mediana y `FBD → MediaBuffer` 86,94 ms. La llamada de entrega al renderizador del firmware tuvo 32,84 ms de mediana, sin ninguna espera de 33 ms añadida en el bucle del cliente. Se mantuvieron ~29,5 entregas/s. El modo asíncrono bajó ~12% la mediana y sustituyó 62 cuadros pendientes, así que el modo síncrono sigue como predeterminado. El cliente entrega buffers del componente al renderizador Binder sin conversión YUV/RGB propia. La espera dentro del renderizador y la composición de la LCD siguen fuera de alcance de la sonda. En estas tres variantes la mediana se mantuvo por encima de 300 ms.

[Evidencia síncrona](diagnostics/m5-mode0.json) · [Sin renderizador](diagnostics/m5-mode1.json) · [Asíncrona](diagnostics/m5-mode2.json)

### Orden de decodificación Qualcomm

El binario de este firmware acepta el índice `0x7f000010` y los valores 1 y 2 en la estructura de 16 bytes, según el código ARM y la estructura QOMX de referencia. La prueba optativa `--decode-order` solicitó el valor 2 en el nodo recién creado y obtuvo éxito. Esta opción se limita al R800x con firmware `3.0.1.E.0.88` y al flujo sintético 480p30. [Definiciones QOMX](https://android.googlesource.com/platform/hardware/qcom/media/+/e048a84/mm-core/inc/OMX_QCOMExtns.h)

| Render con orden de decodificación | AU → devolución, ms | ETB → FBD, ms | FBD → MediaBuffer, mediana | Decodificados / entregados |
|---|---:|---:|---:|---:|
| Síncrono | 429,02 · 760,56 · 761,29 · 761,48 · 725,54 | 58,41 · 268,92 · 270,23 · 271,27 · 240,66 | 457,58 ms | 120 / 120 |
| Asíncrono, un cuadro pendiente | 67,44 · 234,25 · 422,61 · 521,61 · 226,91 | 49,26 · 166,72 · 297,52 · 362,85 · 155,30 | 31,98 ms | 120 / 75 |

El máximo pendiente entre ETB y FBD cayó a 8. Con el render síncrono, la espera se trasladó a la cola posterior al callback, y la entrega de los 120 cuadros dejó la latencia prácticamente igual. En el modo asíncrono, las 52 entregas de la muestra central tuvieron 96,56 / 209,35 / 355,13 / 368,81 / 205,83 ms de mínimo, mediana, p95, máximo y promedio de AU a fin de llamada de render. La mediana cruzó 300 ms en estas condiciones experimentales. El p95 supera 300 ms y se descartaron 45 cuadros en el ensayo. La opción queda fuera del perfil Sunshine predeterminado. Los objetivos de 150 y 80 ms quedan pendientes.

[Evidencia en orden de decodificación](diagnostics/m5-decode-order.json) · [Variante asíncrona](diagnostics/m5-decode-order-async.json)

## Reproducción del ensayo

Usar las dependencias fijadas de M4, más [Opus v1.5.2](https://github.com/xiph/opus/tree/v1.5.2) y `divmodsi4.c` del mismo LLVM compiler-rt 20.1.8. `client/tools/build_moonlight.py` requiere ahora `--opus <árbol-opus>`. Empaquetar con `INCLUDE_MOONLIGHT=1 client/build.sh`. La APK conserva firma v1 y API 10. El helper de Mac requiere Python con `cryptography` y USB ADB.

```sh
python3 client/tools/sunshine.py IP_DE_LAPTOP pair
python3 client/tools/sunshine.py IP_DE_LAPTOP list
python3 client/tools/sunshine.py IP_DE_LAPTOP launch --title Desktop
```

En la laptop se puede seleccionar `encoder = nvenc` y `gamepad = x360` en Sunshine y confirmar en el registro durante Desktop que el encoder inicializado es H.264 NVENC. `joy.cpl` permite validar el mando sin juegos ni aplicaciones adicionales. Hacer sonar un tono en Windows permite comprobar la salida audible aparte de la recepción PCM. [Configuración de Sunshine](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html)

## Resultado físico de Desktop

| Métrica | Resultado |
|---|---|
| Conexión | 11 etapas de Moonlight completadas y apertura de sesión exitosa |
| Vídeo | `OMX.qcom.video.decoder.avc`, 640×360 YUV 4:2:0, 900 AU ingresadas, 898 cuadros decodificados y enviados a la superficie en 59,01 s (15,2 entregas/s). El usuario observó la imagen del escritorio y reportó mala calidad. |
| Arranque | 1,06 s hasta `OMXCodec::start` desde el inicio del backend, 2,07 s hasta su primera salida. |
| Latencia diagnóstica en vivo | 1.408 ms de promedio, 1.767 ms máximo desde `MediaSource` a salida OMX en 898 coincidencias por PTS. El agregado incluye arranque y fin y usa un origen diferente al ensayo controlado. |
| Audio | Opus fijo y AudioTrack a 48 kHz con inicialización exitosa. Cero paquetes Opus recibidos en esta sesión. Audio audible pendiente. |
| Mando | Anuncio Xbox encolado y eventos controlados A/L/R con sus liberaciones aceptados por Moonlight. El usuario no vio un mando en Windows. Los dos pads se conservan en NativeActivity; la entrega simultánea durante el vídeo sigue pendiente. |
| Estado | Batería 47%, sensor de batería 39,0 °C. Una muestra durante la sesión mostró 0% y 26,3 MiB RSS para la app y 9% y 15,7 MiB RSS para mediaserver. |

Queda pendiente distinguir calidad de compresión, problemas de cadencia y presentación de imagen. La segunda sesión a 2 Mbps entregó 1.798 cuadros en 95,58 s desde la primera salida (18,8 entregas/s) y concluyó al alcanzar el límite de 1.800 AU. Recibió 667 paquetes Opus y escribió 320.160 cuadros PCM sin errores. El usuario oyó el sonido de Windows en el Xperia y siguió sin ver el mando virtual en Windows. El registro del host es necesario para resolver el mando y confirmar el encoder NVENC. El framebuffer ADB devolvió negro durante la reproducción por la ruta de superficie de vídeo. Las entregas se miden antes de la LCD y la latencia interactiva extremo a extremo sigue pendiente. Forza se reserva para la RX 6800.

[Evidencia de la sesión](diagnostics/m5-sunshine-desktop.txt)
