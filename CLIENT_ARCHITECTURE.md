# M2 · Arquitectura mínima para API 10

## Primera APK experimental

**Una APK sin root es viable como prueba de un clip local y una URL con `MediaPlayer` y una superficie Android.** Esas APIs operan desde una app normal, con permiso `INTERNET` para red, y seleccionan la ruta Stagefright/OMX del firmware. El siguiente criterio es comprobar si una app normal puede aportar unidades de acceso AVC directamente, con PTS propios y una cola pequeña. Ese backend concreto sigue sin validar. La aplicación mínima se limitaría a vídeo y diagnóstico, con arranque y salida por botones. [MediaPlayer](https://developer.android.com/reference/android/media/MediaPlayer) · [AwesomePlayer de Gingerbread](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/media/libstagefright/AwesomePlayer.cpp)

| Ruta | Qué prueba | Límite |
|---|---|---|
| API pública `MediaPlayer` + `SurfaceHolder` | Reproducción local y progresiva, tiempos de prepared y errores, con permisos normales. | El reproductor no recibe unidades AVC individuales desde la API pública en API 10. Su buffering puede dominar la latencia. |
| Stagefright privado `OMXClient/IOMX → OMXCodec` con `MediaSource` propio | Alimentar SPS/PPS y unidades AVC con PTS, mantener una cola de uno o dos cuadros, entregar a superficie, resetear a un IDR tras pérdidas. | Compilar contra cabeceras lo más cercanas posible a Gingerbread Sony y probar el ABI. Verificar símbolos exportados, permisos Binder y formato de buffers del firmware. |
| OpenMAX IL de Qualcomm | Posible acceso a `libOmxCore.so` y a `OMX.qcom.video.decoder.avc`, con negociación de puertos y buffers. | El acceso directo desde una app puede estar restringido. Que la galería lo abra mediante mediaserver no prueba acceso directo desde UID de app. Ante denegación, mantener la vía de mediaserver y terminar la prueba sin elevar privilegios. |
| MediaCodec | API estándar para unidades de acceso y superficies, usada por Moonlight Android. | Aparece en API 16, fuera del Android 2.3.3 de este equipo. |

Se inventariaron en el R800x `libmedia.so`, `libstagefright.so`, `libstagefright_omx.so`, `libstagefrighthw.so` y `libOmxCore.so`. El camino de trabajo es copiar bibliotecas seleccionadas al host para inspección de ELF y símbolos, sin redistribuir blobs, y hacer una prueba de carga desde una APK normal en otra fase. [OMXCodec de Gingerbread](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/media/libstagefright/OMXCodec.cpp)

## Compilación y controles

Usar `minSdkVersion=10`, `APP_ABI=armeabi-v7a` y una toolchain histórica, con NDK r10e como candidato en Linux x86_64. La compatibilidad del host Apple Silicon se resuelve en un entorno x86_64 separado si se requiere. Comprobar el sysroot realmente elegido por ndk-build, las importaciones de Bionic mediante `readelf`, relocalizaciones y dependencias. No se compiló ni instaló una APK en M2. [NDK archivado](https://github.com/android/ndk/wiki/Unsupported-Downloads) · [ABI ARM](https://developer.android.com/ndk/guides/abis)

Para los pads, usar `NativeActivity` y su `AInputQueue` con `AMotionEvent`. Conservar IDs de puntero conforme vayan entrando y saliendo, calibrar regiones izquierda/derecha y devolver a neutral al levantar el contacto, perder foco o desconectar. ADB confirmó los contactos en el kernel; su recepción en una app con UID normal aún debe probarse. No depender de `/dev/input` desde una APK. [API NativeActivity](https://developer.android.com/ndk/reference/group/native-activity) · [Material de desarrollo Xperia](https://media.gdcvault.com/gdceurope2011/slides/Marc_Hehmeyer_From_iOS_to_Android.pdf)

## Sunshine y Moonlight

Separar la primera prueba de decoder de la sesión de juego. El núcleo `moonlight-common-c` entrega unidades de decodificación por callbacks y abarca RTSP, canales de vídeo/audio y controles. Su CMake incorpora su fork de ENet, nanors y OpenSSL o MbedTLS. Enlazar dependencias compatibles con Bionic antiguo y revisar si una revisión actual compila realmente con el runtime de API 10. Opus se integra como decoder de audio en el cliente. Más adelante verificar con una versión fija de Sunshine el pairing/identidad de host, negociación H.264, arranque, IDR tras pérdida, audio y devolución de mando. El núcleo sirve para reutilizar protocolo. El primer APK de prueba puede aplazarlo y centrarse en alimentar y mostrar AVC. [moonlight-common-c](https://github.com/moonlight-stream/moonlight-common-c) · [Dependencias CMake](https://github.com/moonlight-stream/moonlight-common-c/blob/master/CMakeLists.txt) · [Sunshine](https://github.com/LizardByte/Sunshine)

**Orden mínimo posterior.** APK de diagnóstico con salida por botones, prueba de dos contactos a nivel app, después prueba de unidades AVC con timestamps y cola acotada. Solo tras confirmar vídeo y entrada en API 10 añadir sesión Sunshine.

**M3.** La APK confirmó dos contactos nativos y asignación/liberación de Qualcomm por Binder. Los tres flujos RTSP de prueba corrieron con VIDC. La interfaz propia de envío de unidades AVC y la presentación cuadro a cuadro permanecen como siguiente desarrollo. [Prototipo](CLIENT_PROTOTYPE.md)

**M4.** OMXCodec con un MediaSource propio y renderer IOMX alimentó y entregó cuadros en la unidad. Moonlight ARMv7 está enlazado y cargó en API 10. Pendientes la sesión de Sunshine y el enlace del callback de vídeo a la fuente OMX. [Informe M4](BACKEND_OMX_M4.md)
