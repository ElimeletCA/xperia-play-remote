# M6 · Cadencia y mando Xbox en el R800x

## Mando y encoder de la laptop

Con `controller` activo, ViGEmBus disponible y Xbox 360 seleccionado en Sunshine, el usuario vio en `joy.cpl` el mando y confirmó que los controles probados respondían. El cliente usó el anuncio original de Moonlight para el mando 0, con máscara activa `1` y tipo Xbox. ADB registró las pulsaciones y liberaciones físicas de los gatillos, incluyendo ambos a 255 a la vez. La aplicación M6 comparte la captura por `AInputQueue` con el diagnóstico NativeActivity de M4 y conserva el renderizado sobre el `SurfaceView` de Java. `getWindow().takeSurface(null)` libera únicamente la superficie de decorado para que se cree esa vista de vídeo, manteniendo la cola de entrada nativa.

La laptop informó `Creating encoder [h264_qsv]` antes y después del intento de seleccionar NVENC. Las mediciones se atribuyen a Quick Sync o se identifican como encoder sin reconfirmación individual. La presencia de una RTX 3050 y el parámetro seleccionado en la interfaz no demuestran NVENC durante una sesión. GameStream anuncia `7.1.431.-1`, que no identifica la versión del binario Sunshine. Falta cotejar el registro de inicio y la configuración activa en Windows. [Configuración de encoder, adaptador y mando en Sunshine](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html)

## Cadencia antes de OMX

En la primera sesión diagnóstica a 640×360 y 2 Mbps, con escritorio mayormente estático, Moonlight recibió 1.210 AU completas a 15,34/s. Entraron 1.200 a OMX y el renderizador recibió 1.196 a 15,43/s. En los primeros 270 números de cuadro consecutivos no hubo huecos. Con el patrón animado en primer plano, dos ventanas consecutivas de 90 AU tardaron 3,002 s cada una. La pasada completa entregó 360 de 360 cuadros a 29,53/s. El cambio se observó en la entrada de Moonlight y coincide con la documentación de Sunshine sobre reducción de cadencia cuando la pantalla apenas cambia. La numeración y los tiempos del RTP son un indicador de salida del host. Falta un contador independiente en Windows para separar captura, codificación y envío. [Sunshine `minimum_fps_target`](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html#minimum_fps_target)

La sonda usa reloj monotónico en el Xperia y correlaciona cada AU con ETB, EBD y FBD a través de PTS únicos entregados a OMX. Conserva por separado los timestamps RTP del servidor. El resumen de latencia presenta la AU completa hasta la devolución de la llamada Binder de render y excluye 30 AU de cada extremo. Se registran los huecos de números de cuadro, el rescate de shards de datos por FEC y los errores de bloque que el núcleo expone. Los huecos también pueden aparecer tras solicitudes IDR y no equivalen al número bruto de paquetes perdidos. Los fragmentos representan segmentos de la AU en Moonlight. La sonda no obtiene el total bruto de paquetes RTP perdidos ni el momento de presentación en la LCD.

## Compatibilidad de imagen y latencia

La primera señal Sunshine a 640×360 contiene H.264 High nivel 3.0, Annex B, una referencia, POC tipo 2 y PPS CABAC. El SPS codifica 640×368 con ocho líneas de recorte inferior. El puerto Qualcomm mostró `stride=640`, `slice_height=368`, salida `0x15` (YUV420 semiplanar) y tamaño visible 640×360. `OMX_IndexConfigCommonOutputCrop` devolvió error en ese firmware. El SPS sirve para verificar la geometría declarada y no demuestra por sí solo cuál es el recorte final del overlay. En M4, el flujo `libx264` usó Baseline y `zerolatency`, una referencia, cero B-frames, y AUD en Annex B. Sunshine envía los delimitadores de AU mediante Moonlight, que ya entrega SPS/PPS y unidades completas.

El firmware expone GLES 2.0 y su biblioteca `libstagefrighthw.so` contiene renderizadores Qualcomm con funciones de overlay, publicación de buffers y ajuste de recorte. La aplicación pasa al renderizador el identificador de buffer OMX sin convertir YUV a RGB. Un shader GLES exigiría comprobar acceso al buffer, importar o cargar sus planos con padding y respetar vida útil, crop y formato UV. La medición a 360p en movimiento localizó la mayor demora antes de FBD y en la cola de salida posterior. La llamada Binder sola rondó 33 ms. No se reemplazó el camino del firmware por un shader sin comprobar antes esos costes.

La cola de entrada conserva dos AU. M6 detiene la admisión al alcanzar el límite del ensayo, mantiene el drenaje de OMX y espacia peticiones redundantes de IDR durante una recuperación. Conserva el render síncrono como ruta estable. Los objetivos de 150 y 100 ms siguen pendientes.

## Reproducción

Compilar con las mismas dependencias de [M5](M5_SUNSHINE.md). La APK se genera en `artifacts/xperia-remote-m6.apk`. Abrir `client/tools/m6-pattern.html` en Windows y dejar la animación visible. Con el host emparejado, ejecutar desde la Mac:

```sh
python3 client/tools/sunshine.py IP_LAPTOP launch --resolution 640x360 --bitrate 2000 --frames 300
```

`--resolution 854x480` selecciona la resolución nativa; `--bitrate` acepta también `3000`, `4000` y `5000`. Para comprobar los controles, abrir `joy.cpl` durante una sesión activa. En Sunshine usar `controller = enabled`, `gamepad = x360` y `gamepad_driver = vigembus` si esta última opción figura en la versión instalada. Si el registro indica que falta el bus, usar el instalador gratuito oficial y reiniciar Windows únicamente si el instalador lo solicita. [ViGEmBus 1.22.0](https://github.com/nefarius/ViGEmBus/releases/tag/v1.22.0)

## Matriz física con patrón animado

Cinco pasadas de 300 AU a 30 FPS solicitados, con la cola apta para drenaje y renderizador síncrono. La temperatura de batería al inicio de cada ensayo fue de 41–42 °C. La duración de la entrega se mide entre la primera y la última llamada Binder completadas. El usuario confirmó que ambos ejes se movieron en `joy.cpl` durante la sesión de 854×480 a 4 Mbps. ADB registró 93 estados con componentes izquierda y derecha simultáneamente distintas de cero y retorno exitoso de Moonlight.

| Resolución | Mbps | AU completas/s | Entregados / ingresados | Entregas/s | Mediana / p95 internos |
|---|---:|---:|---:|---:|---:|
| 640×360 | 2 | 30,02 | 298 / 300 | 29,65 | 816 / 838 ms |
| 640×360 | 3 | 30,02 | 297 / 300 | 29,56 | 811 / 837 ms |
| 854×480 | 3 | 30,18 | 299 / 300 | 29,47 | 801 / 856 ms |
| 854×480 | 4 | 30,05 | 300 / 300 | 29,59 | 804 / 855 ms |
| 854×480 | 5 | 30,00 | 299 / 300 | 29,05 | 809 / 857 ms |

La sesión de comprobación de ambos pads a 854×480 y 4 Mbps duró 61 s de entrega. Llegaron **1.797 de 1.800 cuadros**, a 29,44/s, con 814 ms de mediana, 859 ms de p95 y 928 ms de máximo interno. El modo a 4 Mbps tuvo mediana de 675 ms de ETB a FBD, 87 ms de FBD a `MediaBuffer` y 33 ms de llamada Binder, según la pasada corta. El cuello de botella de latencia permanece en el camino previo al callback del componente. La política de 30 FPS del host es independiente de esa ocupación.

A 854×480, el SPS High 3.1 de Sunshine y el Baseline 3.1 sintético declaran una referencia, POC tipo 2, dimensiones codificadas 864×480 y recorte de diez píxeles a la derecha. El puerto de salida Qualcomm negoció `stride=864` y `slice_height=480`. En la matriz Sunshine produjo un slice por AU y la sonda no detectó slices B. La secuencia sintética generada localmente produjo siete slices por cuadro y un GOP de 30. Sunshine emitió IDR al arrancar y al recuperar el flujo, con intervalos largos y variables. Las cinco pasadas tuvieron de 1 a 3 huecos de numeración, de 1 a 3 IDR solicitados por el cliente y cero shards FEC recuperados observados. Los GOP observados incluyen las solicitudes IDR y son límites de las muestras, no una configuración del encoder.

**Perfil de referencia para medir cadencia** 854×480, 30 FPS, H.264 SDR y 4 Mbps. El usuario reportó que la primera pasada se veía aceptable y que la imagen se distorsionaba desde la segunda. La comparación posterior reprodujo la falla y verificó una corrección de geometría. Ni el recuento de cuadros entregados ni el tamaño negociado demuestran la integridad de la imagen en la LCD.

[Evidencia de los cinco perfiles](diagnostics/m6-sunshine-matrix.json) · [Cadencia y mando](diagnostics/m6-controller-and-cadence.txt)

### Comparación de un slice frente a cuatro

FFmpeg sintético ya usaba varios slices y Moonlight documenta que cuatro slices pueden beneficiar a Qualcomm antiguos. M6 permite pedirlos por la capacidad negociada de Moonlight sin cambiar los parámetros del componente OMX. Se repitieron dos pasadas consecutivas de 300 AU a 854×480, 4 Mbps, con el patrón animado y el mismo encoder. QSV respetó ambos valores. [Implementación de referencia en Moonlight Android](https://github.com/moonlight-stream/moonlight-android/blob/master/app/src/main/java/com/limelight/binding/video/MediaCodecHelper.java)

| Slices observados | Entrega | ETB→FBD mediana | AU→render mínimo / mediana / p95 / máximo / media |
|---|---:|---:|---:|
| 1 | 300/300; 29,62/s | 674 ms | 747 / 808 / 851 / 859 / 807 ms |
| 4 | 300/300; 29,61/s | 640 ms | 709 / 771 / 823 / 827 / 774 ms |

Una pasada previa de 360 AU a cuatro slices también entregó todos los cuadros, con mediana de 767 ms y p95 de 820 ms. Usar `--slices 4` para reproducir la variante de menor latencia. La comprobación posterior confirmó la calidad visual de este perfil con la corrección de geometría. Se conserva un slice como valor general y fallback hasta repetir el A/B con AMD AMF. El encoder final puede generar un SPS, GOP o particionado distinto. La reducción de 36 ms de mediana se obtuvo con el mismo ritmo de entrega. Falta reducir la cola de Qualcomm para acercarse a 150 ms o medir un ciclo de entrada a cambio visual. Sin una referencia externa, no se mide la presentación en la LCD.

[Evidencia A/B](diagnostics/m6-slices.json)


## Repetición visual y corrección de geometría

Se reprodujo el patrón animado con el mismo host y se cambió una sola variable entre A, B y C. El usuario observó la LCD durante cada pasada. La corrección se probó primero con los mismos parámetros de C. Luego se retomó el perfil de 4 Mbps y cuatro slices.

| Pasada | Perfil | Observación visual |
|---|---|---|
| A | 640×360, 2 Mbps, un slice | Imagen normal |
| B | 640×360, 3 Mbps, un slice | Imagen normal |
| C | 854×480, 3 Mbps, un slice, APK original | Imagen distorsionada |
| C corregida | 854×480, 3 Mbps, un slice | Imagen clara, mejor que A y B según el usuario |
| Perfil final corregido | 854×480, 4 Mbps, cuatro slices | Imagen clara y retraso de respuesta perceptible |

La llamada Binder declaraba 854 píxeles para las dimensiones codificadas, aunque el OMX Qualcomm expone un `stride` de 864 píxeles. En la APK corregida se consultan las dimensiones del puerto de salida. Cuando el formato es YUV420 semiplanar y el `stride` supera el ancho visible, se pasa la geometría del buffer como dimensiones codificadas y se mantienen las dimensiones visibles originales. A 854×480, ADB confirmó `coded=864x480 visible=854x480` y el usuario confirmó que desapareció la distorsión.

El perfil final entregó 600/600 cuadros en 20,48 s, a 29,25 entregas/s. La latencia interna de AU completa hasta devolución de render tuvo 777 ms de mediana y 885 ms de p95. La mediana ETB→FBD fue 640 ms frente a 33 ms en la llamada Binder de render. El usuario sigue percibiendo input lag. La sonda mide el vídeo dentro del Xperia y no cuantifica el intervalo de pulsación a cambio visible.

[Evidencia de la repetición](diagnostics/m6-visual-retest.txt)
