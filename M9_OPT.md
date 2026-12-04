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

## Five-minute production reconnect / Reconexión de cinco minutos con production

On the RX 6800, the tester confirmed Detroit was in the same scene before the Xperia switched from the experimental profile to production. The game and process on Windows stayed open. The first assisted handoff timed out, the retry started normally, and the measurement begins at the successful stream. No APK or firmware change was needed.

En la RX 6800, el usuario confirmó que Detroit estaba en la misma escena antes de pasar del perfil experimental a production. El juego quedó abierto en Windows. La primera entrega de parámetros al Xperia expiró y el reintento arrancó normalmente. La medición empieza en la conexión exitosa. No se cambió la APK ni el firmware.

| Window / Ventana | Renderer FPS / FPS al renderizador | AU → renderer median / p95 / max (ms) |
|---|---:|---:|
| Startup / Inicio | 25.9 | 309 / 332 / 460 |
| To 30 s / Hasta 30 s | 29.5 | 286 / 321 / 341 |
| 30–60 s | 29.4 | 277 / 324 / 350 |
| 60–90 s | 29.5 | 268 / 322 / 339 |
| 90–120 s | 29.5 | 282 / 322 / 338 |
| 120–150 s | 29.5 | 283 / 323 / 334 |
| 150–180 s | 29.5 | 285 / 323 / 350 |
| 180–210 s | 29.4 | 286 / 324 / 353 |
| 210–240 s | 29.4 | 274 / 325 / 361 |
| 240–270 s | 29.5 | 282 / 324 / 338 |
| 270–300 s | 29.4 | 277 / 322 / 350 |

At 300 seconds, production had delivered 8,837 frames. Peaks were four active credits, four deferred inputs, two network units, and two decoded outputs waiting for read. The watchdog stayed armed, with zero fallback activations and no duplicate or unmatched picture output. Audio continued without errors or concealment, and lidswitchd remained asleep. The previous experimental run delivered 9,200 frames in 312.35 seconds (29.5/s). The stale-output policy skipped zero frames and the watchdog never fired. Together these trials show that reconnecting was sufficient to obtain a stable run under the observed conditions. The experimental policy's value under an active queue buildup remains unverified.

A los 300 segundos, production había entregado 8.837 cuadros. Los máximos fueron cuatro créditos activos, cuatro entradas diferidas, dos unidades en red y dos salidas decodificadas esperando lectura. El watchdog no activó el respaldo y no hubo salidas de imagen duplicadas o sin asociar. El audio siguió sin errores ni ocultación y lidswitchd permaneció dormido. La sesión experimental anterior entregó 9.200 cuadros en 312,35 segundos (29,5/s), con cero descartes por antigüedad y sin activar el respaldo. Reconectar bastó para obtener una sesión estable en estas condiciones. Falta medir el perfil experimental cuando la cola realmente crezca.

The current watchdog starts timing when inputs first defer and updates its progress clock only when the renderer path consumes and releases a frame. With deferred input and more than 450 ms without that signal, it enables an uncapped fallback for the rest of the session. Slow downstream output can therefore trigger the same fallback as lack of decoder progress. The next controlled failure test should distinguish FillBufferDone from render/release progress before evaluating bounded credit recovery. No policy change is promoted from the five-minute run.

El watchdog empieza a medir cuando difiere entradas y actualiza su reloj solo cuando la ruta de renderizado consume y libera un cuadro. Con entradas diferidas y más de 450 ms sin esa señal, deja de aplicar el límite durante el resto de la sesión. Una salida lenta puede disparar el mismo respaldo que una falta de avance del decodificador. La próxima prueba de fallo debe separar FillBufferDone de renderizado y liberación antes de evaluar una recuperación acotada de créditos. Esta medición no justifica promover cambios de política.

## M9-OPT.2 — Bounded recovery / Recuperación acotada

Offline tests of the experimental policy used synthetic monotonic timestamps and simulated progress signals. A ready or checked-out picture classified as downstream congestion and received no additional credit. A deferred input with no output progress received at most two individually spaced trial grants. The policy returned to its normal grant budget after an output release. These tests exercised the decision logic with a synthetic clock. Qualcomm and buffer ownership were exercised separately in the physical output-stall test.

Las pruebas offline simularon ambos atascos con un reloj monotónico. Ante una salida lista o en uso, la política experimental clasificó congestión posterior y mantuvo el límite. Sin avance de salida, permitió como máximo dos créditos de prueba separados en el tiempo. Una liberación restableció el presupuesto normal de la política. La prueba física de congestión comprobó aparte Qualcomm y el reciclaje real.

The tester authorized one 700 ms pause of the Xperia output consumer while Detroit stayed open on the RX 6800 host. At the watchdog decision there were two completed pictures ready and four credits in flight. The experiment classified downstream congestion, issued no extra credit and skipped presentation of one already decoded picture. The stabilized 30–60 s window delivered 884 pictures in 30.01 seconds (29.5/s) with 281 ms median, 328 ms p95 and 339 ms max internal latency. The window containing the stall peaked at 970 ms. No permanent fallback fired. At stop, all 2,301 source buffers and all 2,292 output reads were returned, with zero render failures. Audio processed 7,815 packets with zero concealment or errors. Detroit remained active on Windows.

El usuario autorizó una pausa única de 700 ms del consumidor de salida del Xperia, con Detroit abierto en la RX 6800. Cuando actuó el watchdog había dos imágenes decodificadas listas y cuatro créditos en vuelo. El experimento detectó congestión posterior, no concedió créditos extra y omitió la presentación de una imagen ya decodificada. La ventana estable de 30–60 s entregó 884 cuadros en 30,01 s (29,5/s), con 281 ms de mediana, 328 ms en p95 y 339 ms de máximo. La ventana que incluyó la pausa llegó a 970 ms. No hubo respaldo permanente. Al cerrar se devolvieron los 2.301 buffers de origen y las 2.292 salidas leídas, con cero fallos del renderizador. Se procesaron 7.815 paquetes de audio sin ocultación ni errores. Detroit siguió activo en Windows.

The test confirms recovery from induced downstream congestion. It does not establish the cause of the original spontaneous stall or validate a hardware decoder that remains blocked after the trial grants. The existing reconnect can resume a running game after clean teardown. Exhaustion while OMX read remains blocked still needs a safe teardown path and physical validation. The experimental implementation remains local and the production policy is unchanged.

La prueba confirma la recuperación ante congestión posterior inducida. Queda por identificar el primer disparador del atasco espontáneo y validar qué sucede si OMX sigue bloqueado al agotarse los créditos de prueba. La reconexión existente puede retomar un juego abierto tras un cierre limpio. Falta una salida segura y validada cuando la lectura de OMX sigue bloqueada. El código experimental queda local y la política production sigue intacta.

### Decoder stall deadline / Plazo ante falta de salida

The local experiment limits the entire stream to two temporary grants, spaced by more than 450 ms, with at most six tracked inputs at once. Release progress restores the regular four-credit admission rule and does not replenish the grant budget. After two seconds without output release while input is blocked, the watchdog requests cooperative source shutdown and wakes the network-source wait. The decode thread keeps ownership and runs normal teardown once its read returns. Offline tests passed for the ceiling, spacing, budget persistence, and deadline with and without a deferred buffer. The API 10 APK built and verified with v1 signing. This revision was not installed.

El experimento local permite dos créditos temporales en toda la sesión, separados por más de 450 ms, y un máximo de seis entradas contabilizadas. Al liberarse la salida se retoma la admisión normal de cuatro créditos sin renovar el presupuesto extraordinario. Si pasan dos segundos sin liberar una salida mientras la entrada está bloqueada, el watchdog pide un cierre cooperativo del origen y despierta su espera de red. El hilo de decodificación conserva la propiedad y realiza el cierre normal cuando retorna su lectura. Pasaron las pruebas offline de techo, separación, presupuesto y plazo con y sin entrada diferida. La APK API 10 compiló y verificó su firma v1. Esta revisión no se instaló.

Android 2.3.3 upstream `OMXCodec::read()` can wait indefinitely for output and `stop()` can also wait for an asynchronous state transition. Waking the source does not guarantee either will return if the vendor codec is wedged. The exact Sony binary behavior and the real Qualcomm stall remain physically unverified. Before inducing this failure on the device, implement and verify an independent teardown boundary for the playback worker. The deadline is a request to begin shutdown, not an upper bound on shutdown duration. [Android 2.3.3 OMXCodec source](https://github.com/aosp-mirror/platform_frameworks_base/blob/android-2.3.3_r1/media/libstagefright/OMXCodec.cpp)

El código original de Android 2.3.3 permite que `OMXCodec::read()` espere indefinidamente una salida y que `stop()` espere una transición asíncrona. Despertar el origen no garantiza que estas funciones retornen si el componente del fabricante se atasca. Falta verificar físicamente el comportamiento exacto del binario de Sony y del fallo real de Qualcomm. Antes de provocar ese fallo en el equipo hace falta separar el ciclo de vida del reproductor del selector y verificar que pueda terminar de forma independiente. El plazo inicia una solicitud de cierre y todavía no acota su duración. [Código de OMXCodec de Android 2.3.3](https://github.com/aosp-mirror/platform_frameworks_base/blob/android-2.3.3_r1/media/libstagefright/OMXCodec.cpp)

## M9-OPT.3 — Playback process isolation / Aislamiento del reproductor

An opt-in API 10 build placed playback and its controller transport in a private `:player` process. The selector and supervisor stayed in the main process. Binder carried session health and the stop request. The supervisor waited for Binder death before resuming the same Sunshine application, with at most two automatic retries. The production configuration remains the reference.

In one authorized Detroit test, the probe suppressed progress reports and ignored the cooperative stop while OMX continued running. Android confirmed that player PID 2671 died. The selector process (2323), mediaserver (105) and lidswitchd (116) retained their PIDs. Player PID 2715 resumed the same Sunshine application and opened Qualcomm 1.27 s after the previous player's death. The first full post-reconnect render window recorded 281 ms median, 320 ms p95 and 357 ms max from assembled AU to renderer return. The replacement decoded 3,000 Opus packets with no concealment or errors in the sampled log. These are internal measurements.

A PSS snapshot showed 13,768 KiB combined across both app processes versus 9,037 KiB in the single-process session. The main process did not appear among the busiest processes in one short sample. The test establishes process replacement and Qualcomm reacquisition, with the game still open. A real no-output condition, physical controls after recovery, extended stability and promotion to production require further validation.

Una compilación opcional para API 10 dejó la reproducción y el envío de controles en el proceso privado `:player`. El selector y el supervisor permanecieron en el proceso principal. Binder transportó el estado y la solicitud de cierre. El supervisor esperó la muerte de Binder antes de reanudar la misma aplicación de Sunshine, con un máximo de dos reintentos automáticos. Production sigue siendo el perfil de referencia.

En una prueba autorizada con Detroit, se ocultaron los avisos de progreso y se ignoró el cierre cooperativo mientras OMX seguía funcionando. Android confirmó la terminación del reproductor 2671. El selector (2323), mediaserver (105) y lidswitchd (116) conservaron sus PID. El reproductor 2715 reanudó la misma aplicación y abrió Qualcomm 1,27 s después de la terminación. La primera ventana completa tras reconectar registró 281 ms de mediana, 320 ms en p95 y 357 ms de máximo desde la unidad H.264 ensamblada hasta el retorno del renderizador. El proceso nuevo decodificó 3.000 paquetes Opus sin ocultación ni errores en la muestra. Son medidas internas.

Una muestra PSS dio 13.768 KiB sumados entre ambos procesos frente a 9.037 KiB en la sesión de un solo proceso. El proceso principal quedó fuera de los que más CPU usaron en una muestra breve. La prueba confirma el reemplazo del proceso y la reapertura de Qualcomm con el juego abierto. Quedan por comprobar una falta real de salida, los controles físicos tras recuperar, la estabilidad prolongada y la promoción a production.
