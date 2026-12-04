# M7 · Causa del buffering en Qualcomm OMX

## Comparación controlada

Se usó 640×360 a 30 FPS con Qualcomm `OMX.qcom.video.decoder.avc`, la misma ruta Binder y el renderizador síncrono. Se guardó una muestra privada y temporal de 360 AU del patrón de Sunshine. La captura añadió delimitadores AUD para el reproductor de prueba. Los NAL originales, incluidos SPS y PPS, se conservaron. Se reprodujeron 120 AU desde almacenamiento con el reloj nominal de 30 FPS. Se analizó el intervalo central de 75 cuadros para excluir arranque y drenaje. Los hashes de la APK permiten reproducir el backend sin guardar vídeo del escritorio en el repositorio.

| Fuente | AU → render mediana / p95 / máximo | ETB → FBD mediana | FBD → lectura mediana | Entregados |
|---|---:|---:|---:|---:|
| Sintético desde archivo, 30 FPS | 756 / 757 / 757 ms | 539 ms | 184 ms | 120/120 |
| Sunshine capturado desde archivo, mismo reloj | 790 / 791 / 791 ms | 572 ms | 185 ms | 120/120 |
| Sunshine en vivo, geometría corregida | 815 / 850 / 856 ms | ver registro en vivo | ver registro en vivo | 360/360 |
| Captura, orden de decodificación | 745 / 759 / 760 ms | 285 ms | 449 ms | 120/120 |
| Captura, orden y mínimo de buffers de salida | 580 / 593 / 594 ms | 285 ms | 282 ms | 120/120 |
| Captura, orden, mínimo de salida y FIFO de render | 591 / 604 / 605 ms | 286 ms | 215 ms | 120/120 |
| Captura, orden, mínimo de salida y ocho créditos | 385 / 397 / 398 ms | 87 ms | 151 ms | 120/120 |
| Captura, orden, mínimo de salida y seis créditos | 326 / 336 / 336 ms | 86 ms | 84 ms | 120/120 |
| Captura, orden, mínimo de salida y cuatro créditos | 268 / 268 / 269 ms | 86 ms | 16 ms | 120/120 |

AU→render se mide desde la unidad completa al retorno del renderizador Binder. En la reproducción de archivo la unidad pasa a estar disponible en el reloj sintético. En vivo se usa el timestamp monotónico tomado al ensamblar la AU, que puede incluir la espera en la cola de entrada. Estas medidas no abarcan codificación Windows, la latencia de mando ni la presentación física en LCD.

El retraso persiste sin transporte y con ambos bitstreams. `ffmpeg trace_headers` mostró SPS Baseline nivel 3.0 y PPS CAVLC en el clip sintético frente a High nivel 3.0 y PPS CABAC en Sunshine. En ambos se observó una referencia, POC tipo 2, VUI presente con restricción, `max_num_reorder_frames=0`, `max_dec_frame_buffering=1` y slices I/P. El patrón Sunshine capturado tuvo un slice por AU y tres IDR en 360 AU; el sintético usó cinco slices por AU, GOP de 30 e IDR al inicio de cada GOP. La cola y los callbacks explican la mayor parte de la demora observada. La comparación deja un margen de ~34 ms entre fuentes sin red. Los datos no atribuyen ese margen a CABAC o a un único campo SPS.

El modo Qualcomm de orden de decodificación, aceptado en este firmware, traslada parte de la espera de ETB→FBD a la cola posterior a FBD. Reducir buffers al mínimo reportado baja la cola, aunque aún no elimina el retraso. El experimento final aplica contrapresión antes de ETB. Conserva los buffers asignados y difiere las llamadas Binder cuando hay suficientes cuadros enviados que todavía no han sido entregados. El contador se libera por PTS de salida y, para el flujo verificado sin reordenamiento, retira también los PTS anteriores que quedaron sin salida. Un vigilante restablece el envío sin límite si hay entradas pendientes y no progresa la salida durante 450 ms. Esto evita mantener un bloqueo cuando el flujo en vivo pierde cuadros.

La primera variante de cuatro créditos liberaba exactamente un crédito por salida, sin considerar los PTS de cuadros que nunca salían. Entregó al menos 180 cuadros en vivo antes de bloquear el vídeo y producir descartes e IDR repetidos. El mando de Windows seguía respondiendo. Se cerró únicamente el proceso experimental y se verificó recuperación con 600/600 cuadros del perfil estable. Esta variante se descarta.

## Geometría y controles

Se conservó la corrección 864×480 codificados con 854×480 visibles. En 640×360 se añadió el soporte equivalente para 640×368 codificados con 640×360 visibles. El usuario confirmó que cesaron las imágenes repetidas y el cambio de color en la pasada siguiente. A esa resolución, el texto más pequeño sigue siendo difícil de leer. La respuesta de los controles en Windows fue inmediata según el usuario, incluso durante el bloqueo de vídeo. No se cambió la ruta del mando ni se midió su latencia física.

## Validación con Sunshine en vivo

| Perfil, 30 FPS solicitados | Entrada completa/s | Decodificados / entregados de 900 | Entregas/s | Mediana / p95 / máximo |
|---|---:|---:|---:|---:|
| 640×360, 2 Mbps, un slice | 30,00 | 899 / 899 | 29,64 | 282 / 328 / 339 ms |
| 854×480, 3 Mbps, un slice | 30,02 | 898 / 898 | 29,62 | 287 / 327 / 350 ms |
| 854×480, 4 Mbps, cuatro slices | 30,01 | 900 / 900 | 29,64 | 285 / 328 / 349 ms |

Los tres perfiles aplicaron orden de decodificación Qualcomm, buffers de salida al mínimo informado y cuatro unidades en vuelo. Conservaron el renderizador síncrono. El vigilante no se activó en estas pasadas. El puerto siguió usando los cuatro buffers de entrada habituales. Se intentó el mínimo declarado de un buffer de entrada por separado. Qualcomm aceptó el parámetro pero devolvió `OMX_ErrorHardware 0x80001009` antes de producir un cuadro. La opción se retiró de la APK final.

La pasada final a 4 Mbps pasó de 777 a 285 ms de mediana y de 885 a 328 ms de p95 frente a M6, una reducción del 63 % de la mediana. En ese perfil ETB→FBD tuvo 49 ms de mediana, la espera posterior al callback 53 ms y la llamada Binder de render 32 ms. Las métricas por etapas son distribuciones separadas. El usuario describió la última pasada como excelente en imagen y sensación de respuesta. La temperatura de batería en las dos pasadas nativas fue de 38–39 °C. La app y mediaserver usaron aproximadamente 2,6 % y 16,9 % de los ticks totales de CPU durante la ventana central de 4 Mbps. Los máximos RSS observados fueron 26,8 y 18,5 MiB, respectivamente.

**Configuración validada en la laptop** Intel Quick Sync, H.264 SDR, 854×480, 30 FPS, 4 Mbps y cuatro slices. La primera meta de 300 ms de mediana quedó validada. Quedan los objetivos de 150, 100 y 80 ms. En el replay con cuatro créditos, la mediana entre lectura de la AU y ETB fue 133 ms por las entradas ya solicitadas por `OMXCodec`. Evitar esas solicitudes anticipadas merece la siguiente prueba. El tiempo observado en la llamada al renderizador hace que sustituirlo por GLES tenga menor prioridad. Android 2.3.3 sigue siendo viable para continuar y no hay evidencia para justificar una ROM alternativa en esta fase.

[Evidencia del replay](VALIDATION.md) · [Bloqueo recuperado y prueba a 640×360](VALIDATION.md) · [Validación nativa, CPU y temperatura](VALIDATION.md)

## Reproducción

Abrir el patrón en Windows y dejarlo visible. Para obtener otra muestra temporal, iniciar una sesión de 360 AU con `--capture`. El registro `capture_file` indica el nombre aleatorio guardado en la caché privada de la app. Usar `adb shell run-as org.xperialegacy.remote` para copiar el archivo a una ruta temporal exclusiva de la tarjeta, extraerlo con `adb pull` y borrar ambas copias del teléfono. Usar `client/tools/m4_probe.py 360p30 RESULTADO.json --file MUESTRA.h264 --paced` para el replay a 30 FPS. La comparación de bytes de parámetro se reproduce con `ffmpeg -i MUESTRA.h264 -c:v copy -bsf:v trace_headers -f null -`. Borrar la muestra del patrón de la Mac al terminar.

```sh
python3 client/tools/sunshine.py IP_LAPTOP launch --resolution 854x480 --bitrate 4000 \
  --slices 4 --frames 900 --decode-order --minimum-buffers --credits 4
```

Omitir las tres últimas opciones restaura el perfil M6 de colas sin límite explícito de AU por entregar. La APK de la prueba original y la recompilación pública tienen sumas distintas. Las cuatro bibliotecas nativas y el código ejecutable de las 24 clases Java compartidas coincidieron. La recompilación limpia elimina una clase generada que quedó sin referencias en un directorio de compilación anterior. La suma de la APK pública se publica junto a la release.

## Primera prueba jugable

Con el mismo perfil de 854×480, 4 Mbps, cuatro slices y cuatro créditos, el usuario jugó Microsoft Edge Surf en la laptop con el mando del Xperia. Confirmó que la partida se vio y se sintió excelente. Durante 61,8 s se entregaron 1.800 de 1.800 cuadros, a 29,1 entregas/s, con 279 ms de mediana, 329 ms de p95 y 553 ms de máximo de latencia interna. El vigilante de créditos no se activó. La comprobación se limitó al juego integrado de Edge. [Soporte de mando Xbox en Edge Surf](https://www.microsoft.com/es-es/edge/features/surf-game) · [Evidencia de la sesión](VALIDATION.md)

## Perfil de producción para la laptop

El perfil de producción reproduce los parámetros exactos de la partida con la APK M7, incluida la resolución nativa, el límite de cuatro AU y el render síncrono. Ambas opciones usan H.264 SDR y duran hasta 1.800 AU, alrededor de un minuto con movimiento continuo. El perfil estable conserva la geometría y el bitrate y usa la gestión convencional de buffers.

```sh
python3 client/tools/sunshine.py IP_LAPTOP launch --profile production
python3 client/tools/sunshine.py IP_LAPTOP launch --profile stable
```

La validación de producción corresponde a la laptop con Intel Quick Sync. Quedan pendientes una sesión prolongada y la prueba con AMD AMF y Forza Horizon 5 en el servidor final.
