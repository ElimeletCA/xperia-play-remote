# M9-OPT — Sustained latency and stock-system stability

## CPU persistence / Persistencia de CPU

On the stock R800x, **Protect SD card** remained enabled after the authorized reboot. `lidswitchd` entered `poll_schedule_timeout` and its process CPU counters stayed at one user tick and zero kernel ticks across idle, Wi-Fi reconnection and one close/open cycle that launched Xperia Remote. It was still sleeping during the Desktop run. This confirms persistence in this reboot and capture. Longer observation is pending.

En el R800x original, **Proteger tarjeta SD** siguió activado tras el reinicio autorizado. `lidswitchd` quedó en `poll_schedule_timeout` y su contador se mantuvo en un tick de usuario y cero ticks de kernel durante el reposo, la reconexión Wi-Fi y el ciclo de deslizador que abrió Xperia Remote. Siguió dormido durante Desktop. La recuperación persistió durante este arranque y la prueba. Falta observarla durante más tiempo.

## Instrumentation / Instrumentación

The native trace keeps a bounded ring of complete access units, keyed by the strictly increasing timestamp passed to Stagefright. Each entry also carries the Moonlight arrival sequence and the original PTS. Input and output buffer IDs correlate callbacks and output reuse. Per-frame monotonic stamps cover complete access-unit arrival, source handoff, Binder EmptyThisBuffer entry/return, EmptyBufferDone, FillBufferDone, output dequeue, renderer entry/return, buffer release and refill. The stock vendor renderer includes its internal conversion, which the client cannot time independently. Host frame spacing and client arrival are available in the separate Moonlight samples. Presentation on the LCD is outside this trace.

La traza nativa usa un búfer circular acotado indexado por el timestamp estrictamente creciente entregado a Stagefright. Cada registro conserva la secuencia de llegada de Moonlight y el PTS original. Los identificadores de buffers permiten correlacionar callbacks y reutilización. Los relojes monotónicos cubren recepción de la unidad completa, entrega a Stagefright, llamada Binder de entrada, devoluciones de OMX, salida, renderizado y reciclaje. El renderizador original incluye conversión interna, sin posibilidad de cronometrarla por separado desde el cliente. La cadencia de envío y llegada está en las muestras de Moonlight. La traza termina antes de la presentación física en la LCD.

## Desktop instrument check / Comprobación técnica con Desktop

Unchanged production profile, RX 6800, H.264 SDR 854×480 at 30 FPS, 4 Mbps and four slices.

| Window / Ventana | Delivered / Entregados | Approx. FPS | Internal median / p95 / max, ms |
|---|---:|---:|---:|
| Startup / Inicio | 90 | 23.9 | 312 / 385 / 750 |
| Until 30 s / Hasta 30 s | 794 | 29.4 | 279 / 322 / 341 |
| 30–60 s | 884 | 29.4 | 269 / 326 / 334 |
| 60–90 s | 884 | 29.5 | 282 / 324 / 353 |

All 2,652 frames in the listed windows matched the registered input and output timestamp, with no unmatched/duplicate picture output and no PTS adjustments. Two EBD events lacked a picture association. At 90 seconds, network queue peak was 2, deferred OMX input peak 4, output callback-to-read peak 2, and ETB credit peak 4. No watchdog fallback triggered. Ten credits retired without an output picture under production's policy. The unresolved submission counter includes such records until a FBD is observed, and therefore cannot be interpreted as physical codec depth. The four-credit threshold does not cap the source, deferred, or output queues.

Las 2.652 entregas de las ventanas se asociaron con entrada y salida por timestamp. No hubo salidas de imagen duplicadas o sin asociar ni ajustes de PTS. Dos EBD no correspondieron a una imagen trazada. A los 90 s se observaron hasta dos unidades en red, cuatro entradas diferidas, dos salidas esperando lectura y cuatro créditos de entrada. El watchdog no entró en respaldo. Se retiraron diez créditos sin imagen de salida. El contador de envíos sin FBD incluye esos registros, por lo que no mide la profundidad física de OMX. El límite de cuatro créditos no abarca las colas anteriores o posteriores.

The largest steady median was source-to-ETB at 131–133 ms, followed by ETB-to-FBD around 85 ms, output wait at 17–18 ms and the vendor render call around 32 ms. This Desktop run did not reproduce growing latency. The phone generally used 38–56% CPU with one 80% sample, had about 169 MiB free and a 39 °C battery reading. On the complete 100-second run, 2,948 outputs were handed to the renderer. The Moonlight summary separates absent and discarded access units from renderer skips. This is a technical check. Comparisons between game and Desktop are unsuitable for attributing an optimization.

La mayor mediana sostenida fue de Stagefright a ETB, 131–133 ms, seguida de unos 85 ms entre ETB y FBD, 17–18 ms de espera de salida y cerca de 32 ms en el renderizador. Desktop no reprodujo el aumento progresivo de latencia. El Xperia usó de 38 a 56% de CPU en la mayoría de muestras, con una muestra al 80%, unos 169 MiB libres y 39 °C en el sensor de batería. La sesión completa de unos 100 segundos entregó 2.948 cuadros al renderizador. El resumen de Moonlight separa unidades ausentes y descartadas de los cuadros omitidos por el renderizador. Esta comprobación técnica no permite atribuir diferencias entre un juego y Desktop a una optimización.

## Reproduced buildup in Detroit / Acumulación reproducida en Detroit

At the tester's request the second run used Detroit: Become Human. The RX 6800 and `production` profile were unchanged. The Windows scene and shader/cache state were not independently verified at each window.

A startup stall at about two seconds fired the existing input-credit watchdog. It permanently bypassed the four-credit gate for the rest of this session. The dominant sustained delay then appeared **after FillBufferDone**, while the completed output waited to be read. Decoding also took longer. The renderer call itself stayed near 23–24 ms median in the loaded windows. No picture output mismatches, duplicate FBD or PTS adjustments were recorded in these windows.

Por solicitud del usuario, la segunda sesión se hizo con Detroit: Become Human. Se mantuvieron la RX 6800 y el perfil `production`. La escena y el estado de los shaders no se verificaron de forma independiente en cada ventana. A los dos segundos aproximadamente, un atasco inicial activó el watchdog y anuló el límite de cuatro créditos durante el resto de la sesión. El mayor retraso sostenido apareció **después de FillBufferDone**, mientras la salida decodificada esperaba lectura. La decodificación también tardó más. La llamada al renderizador tuvo una mediana cercana a 23–24 ms en las ventanas con carga. En esas ventanas no hubo salidas de imagen sin asociar, FBD duplicados ni ajustes de PTS.

| Window / Ventana | Renderer FPS | AU → renderer median / p95 / max, ms | FBD → read median, ms | ETB → FBD median, ms | Peak decoded output queue |
|---|---:|---:|---:|---:|---:|
| Startup / Inicio | 9.1 | 318 / 2216 / 2417 | 17 | 87 | 3 |
| Until 30 s / Hasta 30 s | 16.2 | 1631 / 1960 / 2416 | 1078 | 555 | 17 |
| 30–60 s | 14.0 | 1871 / 1964 / 1973 | 1242 | 624 | 18 |
| 60–90 s | 20.8 | 1093 / 1882 / 2010 | 714 | 347 | 18 |

`lidswitchd` stayed asleep in observed samples. The recurrence therefore neither required the system daemon fault nor matched the clean Desktop baseline. By the 90-second window the client reported seven absent network frames and eighteen ingress drops cumulatively, with one FEC recovery. Audio at approximately 90 seconds had decoded 9,000 packets without concealment or errors.

`lidswitchd` permaneció dormido en las muestras observadas. Por tanto, la acumulación no requirió el fallo de CPU ni se reprodujo en la prueba técnica de Desktop. Cerca de 90 s, el cliente informó siete cuadros ausentes en la red, dieciocho descartes de entrada acumulados y una recuperación FEC. El audio había decodificado 9.000 paquetes sin ocultación ni errores.
