# R800x stock firmware CPU investigation / Diagnóstico de CPU del R800x original

## Physical observations / Observaciones físicas

Android 2.3.3, build `3.0.1.E.0.88`. With Wi-Fi off, the slider stationary and no stream running, the stock `lidswitchd` process saturated the single CPU. The process ran as root with one thread. Short samples taken across USB disconnect and reconnect had the same median CPU share, about 100%, when classified by both charger state and USB configuration. Stopping Xperia Remote's SliderService left the stock daemon at 98% in two samples. Unmounting the SD card through Settings also left it at 96%, and the card was mounted again.

En Android 2.3.3, compilación `3.0.1.E.0.88`, `lidswitchd` saturó el procesador con el Wi-Fi apagado, el deslizador inmóvil y sin streaming. Es un proceso del sistema con un solo hilo. Las muestras con y sin USB tuvieron la misma mediana de ocupación, cercana al 100%, clasificadas por el estado del cargador y de la configuración USB. Al detener SliderService de Xperia Remote, el proceso original siguió al 98% en dos muestras. Desmontar la tarjeta SD desde Ajustes lo dejó al 96%. La tarjeta se volvió a montar.

## Reversible recovery / Recuperación reversible

In the original Android storage settings, enabling **Protect SD card** changed `persist.service.backcover` from 0 to 1 and moved the same daemon PID from runnable to sleeping. It later showed `poll_schedule_timeout` and stopped accumulating CPU time. The condition stayed clear immediately after reversing the setting. Wi-Fi and Xperia Remote's opt-in service were restored and idle load remained low initially. The busy loop returned during the subsequent Desktop test, so the toggle is a temporary recovery. The exact transition that reintroduces it is unresolved. Enabling the same setting again cleared the condition a second time.

En **Ajustes → Configuración de almacenamiento**, activar **Proteger tarjeta SD** cambió `persist.service.backcover` de 0 a 1. El mismo PID dejó de ejecutarse continuamente y pasó a esperar en `poll_schedule_timeout`. El alivio se mantuvo justo después de volver a desactivar la opción. Se restablecieron el Wi-Fi y el servicio opcional de Xperia Remote. El bucle volvió durante la prueba posterior de Desktop, por lo que el cambio sirve como recuperación temporal. Sigue por identificar el disparador exacto. Activar la opción una segunda vez volvió a aliviar la condición.

## Firmware findings / Hallazgos del firmware

The stock binary opens input devices and `/dev/synaptics_ctrl`, talks to BackcoverService and the storage daemon, and updates SD handling when the back cover changes. Static analysis shows an immediate retry when the main `select()` call fails. The live failing descriptor and return code remain unknown because the ordinary ADB shell cannot read the privileged process's file descriptors or trace its system calls. An early BackcoverService connection error is observed during boot and the service registers later. That boot message does not establish a persistent Binder reconnection loop.

El binario original abre dispositivos de entrada y `/dev/synaptics_ctrl`, se comunica con BackcoverService y el servicio de almacenamiento y ajusta el tratamiento de la SD al cambiar la tapa. El análisis estático muestra un reintento inmediato si falla el `select()` principal. La shell ADB normal no puede leer los descriptores ni trazar las llamadas del proceso privilegiado, así que el descriptor y el error concretos siguen sin confirmarse. Durante el arranque se observó un fallo temprano de conexión a BackcoverService y el servicio se registró después. Ese mensaje no prueba una reconexión continua.

A short capture recorded two SW_LID edges during the broader test. A second eight-second capture recorded none. The MSM I²C interrupt rate was around 1,100/s in both busy and recovered samples, so it did not distinguish the two states. A Sony community user reported comparable high `lidswitchd` CPU in 2011 on the AT&T Xperia Play with a different firmware. This is historical corroboration, not a fix for this R800x. [Sony community report](https://community.sony.co.uk/t5/other-general/cpu-load-issue/m-p/2873814/highlight/true)

Una captura breve registró dos transiciones SW_LID en el conjunto de pruebas. Una segunda captura de ocho segundos no registró ninguna. La interrupción MSM I²C rondó 1.100 por segundo tanto con el proceso ocupado como recuperado. Un usuario de la comunidad de Sony informó en 2011 un consumo comparable de `lidswitchd` en un Xperia Play de AT&T con otro firmware. [Reporte histórico en la comunidad de Sony](https://community.sony.co.uk/t5/other-general/cpu-load-issue/m-p/2873814/highlight/true)

## Production comparison / Comparación con production

| Metric / Métrica | Before / Antes | After toggle / Tras el ajuste |
|---|---|---|
| Idle CPU / CPU en reposo | Approximately 100%, with `lidswitchd` at 97–98% | 8–11% after restoring Wi-Fi, including the sampler |
| Total CPU during stream / CPU total durante el stream | Approximately 99–100% in Detroit | Initially 41–42% in Desktop, then saturation returned |
| Free RAM during stream / RAM libre durante el stream | 152 MiB | 171 MiB |
| Battery sensor / Sensor de batería | 42 °C | 40 °C |
| Renderer output / Entrega al renderizador | No equivalent timed sample / Sin muestra temporal equivalente | 3,142 submissions over 108.70 s, 28.9/s |
| Internal video latency / Latencia interna de vídeo | About 1.83 s median and 1.91–1.93 s p95 in late Detroit samples | 279–280 ms median and 323 ms p95 in two Desktop windows |
| Audio / Audio | No matched run / Sin prueba equivalente | User confirmed normal sound. 10,881 Opus packets, zero errors or concealment |
| Controls / Controles | Physical controls in Detroit / Mando físico en Detroit | Stick and button delivery logged; ADB launch omitted the saved Y inversion |

The stream measurements use different scenes and host workloads. They document the observed behavior and cannot isolate the latency benefit of the stock toggle. Video latency ends at renderer return, before LCD presentation. The production profile and firmware were preserved.

Las pruebas de streaming usan escenas y cargas distintas del servidor. Las cifras muestran el comportamiento observado y no aíslan cuánto redujo la latencia el ajuste original. La medición termina cuando retorna el renderizador, antes de la presentación en la LCD. Se conservó el perfil production y el firmware.

### Follow-up with SD protection enabled / Seguimiento con la protección activada

After the second toggle, SD protection stayed enabled throughout an autonomous Desktop session. The daemon remained in `poll_schedule_timeout` at the end. Production submitted 2,488 frames over 87.83 s (28.3/s). In the final 658-sample window, internal video latency was 894 ms median and 961 ms p95 despite the daemon remaining asleep. The audio path decoded 8,658 Opus packets without concealment or errors. The user confirmed that the saved left-stick Y direction worked when the stream was started from the Xperia's selector. The SD was still mounted at the end. Duration and recurrence across another boot remain unverified.

Tras el segundo cambio, la protección de la tarjeta SD siguió activada durante una sesión autónoma de Desktop. El proceso seguía en `poll_schedule_timeout` al terminar. Production entregó 2.488 cuadros en 87,83 s (28,3/s). En la última ventana de 658 muestras, la latencia interna de vídeo llegó a 894 ms de mediana y 961 ms en p95 pese a que el proceso seguía en reposo. El audio decodificó 8.658 paquetes Opus sin ocultación ni errores. El usuario confirmó que el eje Y izquierdo respetó el ajuste guardado al arrancar desde el selector del Xperia. La SD seguía montada al terminar. Falta validar la duración del alivio y si persiste tras otro reinicio.
