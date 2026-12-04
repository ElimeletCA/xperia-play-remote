# M4 · Qualcomm OMX directo

La APK instala y ejecuta el backend nativo ARMv7 con el Sony Ericsson R800x, Android 2.3.3, compilación 3.0.1.E.0.88 y UID normal. El backend usa `OMXClient → IOMX → OMXCodec` de Stagefright con el nombre exacto `OMX.qcom.video.decoder.avc`. No invoca MediaPlayer para estos pases y no implementa decodificación de vídeo por software.

Un `MediaSource` propio divide Annex B mediante AUD, extrae SPS y PPS iniciales, arma AVCC, fija ancho y alto y entrega un único AU por lectura. El lector conserva únicamente el delimitador del AU siguiente, con un límite de 512 KiB por AU. Es un lector síncrono, sin una cola de AUs preensamblados. Se registran por separado los buffers que OMXCodec pide, los que devuelve al origen y los que entrega a la aplicación. Las devoluciones del origen corresponden al ciclo de copia/consumo del MediaSource, y no permiten fechar el callback interno `EmptyBufferDone` del componente.

OMXCodec configura la entrada, consulta y renegocia la salida, asigna buffers compatibles e implementa las transiciones OMX y callbacks internos. La salida real reportó formato `0x15`. La APK toma la `ISurface` del SurfaceView y crea `IOMXRenderer` a través de mediaserver. Cada cuadro con identificador de buffer se envía al renderizador remoto antes de soltar su referencia. Se registró la devolución de cada buffer de salida. Se usó el componente exacto, sin fallback software. La apertura JNI directa de M3 no formó parte de este camino. [OMXCodec de Gingerbread](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/media/libstagefright/OMXCodec.cpp) · [Integración de render de referencia](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/media/libstagefright/AwesomePlayer.cpp)

## Resultados físicos

Clip local conocido de 360p30 y luego una fuente HTTP Annex B por Wi-Fi. FFmpeg genera 4 s de movimiento en tiempo real, Baseline sin B‑frames y un IDR cada segundo. Wi-Fi existente, sin proxy externo. El ensayo deja al OMX del firmware manejar su número de buffers. Los PTS del prototipo se generan por índice nominal; para Sunshine se debe preservar el timestamp real y manejar cambios de SPS/PPS, discontinuidades y recuperación por IDR.

| Wi‑Fi | AU recibidas / entregadas / devueltas al origen | Decodificados / enviados a IOMXRenderer / liberados | Inicio OMX / primera salida | Ritmo de entrega | AU entregada → salida media / máx. |
|---|---:|---:|---:|---:|---:|
| 360p30 | 120 / 120 / 120 | 120 / 120 / 120 | 201 / 442 ms | 27,8 cuadros/s | 701 / 846 ms |
| 480p30 | 120 / 120 / 120 | 120 / 120 / 120 | 193 / 426 ms | 29,5 cuadros/s | 677 / 735 ms |
| 480p60 | 240 / 240 / 240 | 240 / 240 / 240 | 249 / 468 ms | 29,5 cuadros/s | 701 / 731 ms |

El ritmo divide los intervalos entregados entre el tiempo transcurrido desde la primera salida hasta el fin del bucle. Es una medida del camino decoder–renderer, no de presentación fotónica. La llamada a render ocupó la mayor parte del tiempo del bucle. En 480p60 la fuente tardó 7,19 s en escribir los datos de un clip nominal de cuatro segundos, consistente con contrapresión TCP y un camino de salida efectivo cercano a 30. En 30 FPS, el decodificador había consumido 52 unidades al entregar el cuadro 30. Esa diferencia muestra acumulación en el pipeline interno aunque la aplicación solo conserve el delimitador de la siguiente AU. No se descontó esa acumulación del tiempo informado.

No se registraron errores, descartes en esta aplicación ni cierres anómalos del codec en los tres ensayos. Batería a 39 °C en las muestras; corte a 45 °C. CPU de app y mediaserver por diferencia de ticks en una ventana corta de GPU/OMX activa, respectivamente 1,0 %/11,4 %, 1,3 %/17,7 % y 2,0 %/17,3 %. RSS máxima de app ~24 MiB y mediaserver 15–19 MiB (página de 4 KiB). Mínimos de MemFree de 123–129 MiB. No se sumaron los buffers del kernel al RSS. La sonda no mide latencia de red, tiempo puro del VIDC ni botón a fotón. No hay contador de presentación física de LCD en estas pruebas.

[Control local](diagnostics/m4-local-360p30.json) · [360p30](diagnostics/m4-wifi-360p30.json) · [480p30](diagnostics/m4-wifi-480p30.json) · [480p60](diagnostics/m4-wifi-480p60.json)

## Moonlight y controles

Desde `ff760406382ab819c1d371e954ac6a3de4f9984a` se compiló y enlazó el núcleo ARMv7, su ENet y nanors. El shim aporta `SIZE_MAX` y usa el `memalign` real de Bionic con validación de alineación para nanors. El runtime de división viene de LLVM compiler-rt 20.1.8. El backend criptográfico es Mbed TLS 3.6.5, commit `e185d7fd85499c8ce5ca2a54f5cf8fe7dbe3f8df`, con PSA y la fuente de entropía normal de la biblioteca. En el equipo se probó carga JNI, inicialización de estructuras del núcleo, reloj, socket ENet/UDP enlazado a loopback, inicialización PSA, RNG, AES-GCM y rechazo de etiqueta alterada. El binario aún no inicia una sesión GameStream, ni ha sido probado con certificados, Opus o multicast real. [Sonda física](diagnostics/m4-moonlight.txt)

El panel NativeActivity separa estado de entrada y presentación: conserva IDs de contacto, estado completo con bitmask Xbox, ejes con signo, zona muerta configurable desde ADB entre 0–40 %, y L/R digitales como botones y gatillos opcionales. La UI lee el estado a 10 Hz. Al soltar un contacto se neutraliza su eje y al salir se limpia el estado. Se comprobaron botones físicos y máscaras simultáneas en M4. Los eventos sintéticos de L/R corroboraron los bits 0x0100/0x0200. Queda pendiente una muestra explícita de ambos pads bajo la versión M4. [Prueba de controles](diagnostics/m4-pads.txt)

## Preparar Windows para la primera imagen

1. En el PC, instala [Sunshine para Windows x64](https://github.com/LizardByte/Sunshine/releases/latest) con el instalador oficial. Ejecuta Sunshine y abre su interfaz en `https://localhost:47990`. Crea sus credenciales en el PC.
2. Deja el PC y el Xperia en la misma LAN. Si Windows solicita acceso de firewall, habilítalo para el perfil **Privado**. Mantén **UPnP desactivado**, sin abrir puertos en el router.
3. En Sunshine, verifica que aparezca **Desktop** y que el inicio del host detecte **AMD AMF**. Informa la IP privada del PC y la versión de Sunshine. El PIN se introducirá en la pestaña **PIN** cuando la aplicación inicie el emparejamiento. [Guía del anfitrión](https://docs.lizardbyte.dev/projects/sunshine/latest/md_docs_2getting__started.html) · [Configuración AMD](https://docs.lizardbyte.dev/projects/sunshine/latest/md_docs_2configuration.html)

El tramo pendiente del cliente es emparejamiento autenticado, selección de Desktop y paso de `submitDecodeUnit` al MediaSource conservando el timestamp y las unidades de configuración. No rebajar la autenticación para facilitar la prueba. Usar 360p30 H.264, SDR y sin audio/control en la primera escena. En paralelo, determinar si se puede limitar más el pipeline interno del OMX sin bloquear el arranque, usando la métrica de unidades entregadas menos cuadros devueltos.

## Reproducción de la compilación

Partir de los requisitos de [M3](CLIENT_PROTOTYPE.md), conservar el keystore, y añadir:

- Cabeceras en `GINGERBREAD_HEADERS/{base,core,hw,cxx}`: bucles de extracción de `include.tar.gz` del branch Gingerbread de AOSP para `platform/frameworks/base`, `platform/system/core`, `platform/hardware/libhardware`, y el [runtime C++ NDK r9](https://android.googlesource.com/platform/prebuilts/ndk/+/kitkat-release/9/sources/cxx-stl/system/include/).
- Leer al host los `.so` del firmware para `stagefright utils media binder surfaceflinger_client android_runtime log` con ADB. Generar stubs ARM de enlace con `python3 client/tools/firmware_stubs.py <copias> <stubs> --lld <ld.lld> --nm <llvm-nm>`. `FIRMWARE_LIBS` debe señalar **solo** esos stubs. Son intermediarios de enlace y no se empaquetan. El APK resuelve las bibliotecas reales en el teléfono.
- Definir `ANDROID_SYSROOT` con `usr/include` y `usr/lib` ARM API 9. Obtener los árboles fijados de Moonlight con sus submódulos, Mbed TLS y [compiler-rt builtins 20.1.8](https://github.com/llvm/llvm-project/tree/llvmorg-20.1.8/compiler-rt/lib/builtins). Con `llvm-ar` en PATH, ejecutar `python3 client/tools/build_moonlight.py --core <core> --mbedtls <mbedtls> --runtime <builtins> --sysroot <sysroot> --lld <ld.lld>`. Luego `INCLUDE_MOONLIGHT=1 client/build.sh`. El empaquetado conserva firma v1 y Android API 10.
