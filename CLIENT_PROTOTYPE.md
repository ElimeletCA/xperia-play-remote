# M3 · Xperia Remote

## APK e interfaz

Xperia Remote es una aplicación experimental para Android 2.3.3, API 10. Usa una actividad horizontal con SurfaceView, MediaPlayer y una capa de diagnóstico. Tiene el permiso normal INTERNET. La biblioteca ARMv7 incorpora una sonda OpenMAX y una segunda actividad con NativeActivity y AInputQueue. El firmware permanece intacto.

- En reproducción, **Start** vuelve a abrir la fuente, **Select** cambia a diagnóstico, arriba muestra el estado y abajo lo oculta. Cuando el diagnóstico está visible, **Start** abre el panel nativo.
- En el panel nativo, **Select** vuelve. La app distingue el círculo físico por scan code 305 del botón Atrás. Las teclas registradas por Android incluyen las direcciones ya rotadas en el plano horizontal. Los pads distinguen contactos por ID, muestran coordenadas y un valor lineal de −1 a 1 por eje. El centro y los extremos son valores iniciales que deben calibrarse antes de jugabilidad.
- Para un mando Xbox futuro, usar cruceta digital, Start/Back, L/R como LB/RB, cruz/círculo/cuadrado/triángulo como A/B/X/Y. Probar pad izquierdo como LX/LY y el derecho como RX/RY o como aceleración/freno. La ausencia de contacto debe devolver al centro.

El R800x recibió e instaló la APK por ADB. En pruebas físicas, **NativeActivity recibió dos contactos del Synaptics simultáneos**, además de pulsaciones. La primera revisión sufrió un ANR en el panel. Se limitó la cantidad de eventos procesados en cada iteración nativa y la frecuencia de actualización de la interfaz. La evidencia de eventos contiene tanto teclas físicas con scan code como pruebas ADB con scan code 0. [Entrada observada](diagnostics/m3-input.txt)

## Compilación reproducible

En macOS, usar JDK 17, Clang, LLD ELF y Android Build Tools **35.0.0**. El código Java se compila contra el **android.jar de Android 2.3.3/API 10**, no contra una API reciente. Los dos ELF ARM32 se compilan con Clang para `armv7a-linux-androideabi10`, hash ELF SysV y las cabeceras y stubs API 9. La API nativa pública usada está disponible desde API 9; el manifiesto exige API 10.

1. Descargar el [SDK Platform Android 2.3.3 r02](https://dl.google.com/android/repository/android-2.3.3_r02.zip) y [Build Tools 35.0.0 para macOS](https://dl.google.com/android/repository/build-tools_r35_macosx.zip). SHA-1 de los ZIP según índice de Google: `887e37783ec32f541ea33c2c649dda648e8e6fb3` y `93ab8ce91230e067b5add4bfa79919c52b27f072`.
2. Extraer el [sysroot ARM API 9 de AOSP](https://android.googlesource.com/platform/prebuilts/ndk/+archive/kitkat-release/9/platforms/android-9/arch-arm/usr.tar.gz). Usar su carpeta `include` como `ANDROID_NATIVE_HEADERS` y `lib` como `ANDROID_ARM_LIBS`. El SDK local usa únicamente cabeceras y stubs necesarios; la APK no contiene bibliotecas propietarias del Xperia.
3. Desde el directorio del proyecto, ejecutar:

```sh
JAVA_HOME="/ruta/jdk17/Contents/Home" \
ANDROID_JAR="/ruta/ap10/android.jar" \
ANDROID_BUILD_TOOLS="/ruta/build-tools/35.0.0" \
ANDROID_NATIVE_HEADERS="/ruta/sysroot/usr/include" \
ANDROID_ARM_LIBS="/ruta/sysroot/usr/lib" \
ELF_LLD="/ruta/ld.lld" client/build.sh
adb -d install -r artifacts/xperia-remote-m3.apk
adb -d shell am start -n org.xperialegacy.remote/.RemoteActivity
```

El script crea una clave de depuración privada local fuera del repo y firma en v1 (JAR), verificada para API 10. Conservar el mismo keystore para actualizar esta APK. [APK](artifacts/xperia-remote-m3.apk)

El servidor temporal se ejecuta con FFmpeg y, para pruebas RTSP, MediaMTX. `python3 client/tools/probe.py --usb mp4 360p30 diagnostics/pase.json` prueba el MP4 de 360p mediante HTTP y ADB. Quitar `--usb` para un pase por la IP de la LAN, si el R800x tiene asociación e IP. Los modos `ts`, `hls`, `http-hls` y `rtsp` son sondas de fuentes continuas o segmentadas. El servidor se limita al Xperia y se detiene al terminar. En modo USB, el puerto ADB temporal se retira al cerrar.

## Backend Qualcomm y Sunshine

La JNI de la APK normal cargó `libstagefright.so` y `libOmxCore.so`, localizó las funciones OMX, ejecutó `OMX_Init` y enumeró `OMX.qcom.video.decoder.avc`. `OMX_GetHandle` directo devolvió **0x80001000 (OMX_ErrorInsufficientResources)**. `/dev/msm_vidc_dec` figura como `0660 system:audio` y la app tiene UID ordinario con grupo INTERNET. Ese contraste es consistente con una barrera al acceder directamente al driver. La causa concreta del código de proveedor quedó sin probar. MediaPlayer en mediaserver sí operó el VIDC.

La sonda separada por Binder llegó al servicio normal `media.player`, enumeró 26 nodos IOMX, asignó `OMX.qcom.video.decoder.avc` con estado 0 y lo liberó con estado 0 desde el UID de la APK. Esto confirma la ruta de mediación sin root. El siguiente tramo es agregar `OMXCodec::Create` y `MediaSource` a medida, o instrumentar directamente los buffers Binder con una superficie. Compilar cabeceras y verificar ABI antes de pasar buffers o invocar objetos C++ privados. Luego probar una cola de 1–2 unidades de acceso, contadores de envío y devolución de buffers, PTS independientes, SPS/PPS y recuperación por IDR. La prueba actual no implementa esa interfaz ni un decoder software. [API OMXCodec de Gingerbread](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/include/media/stagefright/OMXCodec.h)

Se cruzó `moonlight-common-c` ff760406382a con ARMv7 y un sysroot público API 9, usando headers Mbed TLS y el ENet del submódulo. **31 de 33 unidades** produjeron objetos. El nanors incorporado encontró `SIZE_MAX` ausente en el sysroot y `posix_memalign` sin declarar. La sonda de enlace todavía detectó símbolos PSA de Mbed TLS, entradas Reed–Solomon y helpers de división EABI. Esto identifica el trabajo de port y enlazado, sin afirmar que el protocolo falle en Gingerbread. Se necesitan una pequeña capa de alineación/compatibilidad, un runtime EABI y una biblioteca crypto ARM con PSA. Después habrá que negociar pairing HTTPS, cifrado de control, RTSP/RTP, recuperación y audio con Sunshine real. El núcleo ofrece `submitDecodeUnit` como punto de integración posterior. [Resultado de compilación](diagnostics/m3-moonlight-build.json) · [Upstream](https://github.com/moonlight-stream/moonlight-common-c)
