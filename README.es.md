# Xperia Remote

[English](README.md) · [Primera beta](https://github.com/ElimeletCA/xperia-play-remote/releases/tag/v0.1.0-beta) · [Compilación](BUILD.md) · [Diagnóstico del deslizador original](SLIDER.md)

Xperia Remote recupera un Sony Ericsson Xperia Play de 2011 con el táctil frontal averiado y lo convierte en un cliente portátil para transmitir juegos de PC. Conserva Android 2.3.3, los botones, los dos pads originales y el decodificador Qualcomm H.264. El objetivo es volver a usar el equipo para jugar por la red local con su software y controles originales.

## Funciones disponibles

- Emparejamiento autenticado con Sunshine y acceso al escritorio o a las aplicaciones anunciadas usando Moonlight common-c.
- Decodificación H.264 SDR por hardware y salida nativa a 854×480, con la corrección del ancho de fila y el recorte visible de Qualcomm.
- Audio Opus estéreo y controles compatibles con Xbox por medio de ViGEmBus en Windows. Se probaron los dos pads, la cruceta, los botones y los gatillos digitales.
- Un perfil Qualcomm de menor latencia y un perfil estable alternativo.

La herramienta de la estación de trabajo empareja con Sunshine y prepara la sesión por ADB USB. El Xperia recibe vídeo y audio directamente por la LAN. El código nativo ARMv7 conecta Moonlight common-c con OMX por Binder y con el renderizador del firmware. Los eventos de los controles vuelven a Sunshine. La estación de trabajo queda fuera del trayecto multimedia.

## Requisitos e instalación

- El dispositivo probado es el **Xperia Play R800x**, Android **2.3.3 (API 10)**, firmware **3.0.1.E.0.88**, ARMv7 y 512 MB de RAM instalados. La compatibilidad con otras variantes está pendiente. Se probó con el firmware original, sin root ni desbloqueo.
- Una LAN con el Xperia y un PC que ejecute [Sunshine](https://docs.lizardbyte.dev/projects/sunshine/latest/). La primera beta se probó en Windows con Intel Quick Sync. Para usar los controles en Windows, habilita la entrada de mando y selecciona Xbox 360 con ViGEmBus si está disponible.
- Una estación de trabajo con ADB USB, Python y `cryptography`. Activa la depuración USB y comprueba el acceso con `adb devices`.

Descarga la APK y su SHA-256 de la [release beta](https://github.com/ElimeletCA/xperia-play-remote/releases/tag/v0.1.0-beta), o sigue [BUILD.md](BUILD.md) para compilarla. Instala con `adb -d install -r xperia-remote-m7.apk`. Para actualizar una instalación previa se requiere la misma clave de firma.

Conecta el PC y el Xperia a la misma LAN, y deja disponible `Desktop` en Sunshine. Ejecuta el emparejamiento una vez e introduce en el panel web de Sunshine el PIN que muestra la herramienta:

```sh
python3 -m pip install cryptography
python3 client/tools/sunshine.py IP_LAN_DEL_PC pair
python3 client/tools/sunshine.py IP_LAN_DEL_PC list
python3 client/tools/sunshine.py IP_LAN_DEL_PC launch --profile production
```

`production` selecciona **854×480, 30 FPS, H.264 SDR a 4 Mbps, cuatro slices y un máximo de cuatro unidades de vídeo en vuelo**. Usa el orden de decodificación Qualcomm y el mínimo de buffers de salida que informa el componente. `--profile stable` conserva la resolución y el bitrate y usa la gestión convencional de buffers. Estos perfiles forman parte de una beta.

## Resultados físicos

El usuario jugó Microsoft Edge Surf en el Xperia por Sunshine y aprobó la imagen y la respuesta. Se entregaron al renderizador **1.800 de 1.800 cuadros** en 61,8 segundos, a **29,1 cuadros/s**. La latencia interna de vídeo fue de **279 ms de mediana** y **329 ms de p95**. Son tiempos desde la recepción de una unidad H.264 completa hasta el retorno de la llamada al renderizador. La latencia interactiva desde la pulsación hasta la LCD y la cadencia física de la pantalla siguen sin medirse. Consulta la [validación física](VALIDATION.md) y el [diagnóstico de latencia](LATENCY_ROOT_CAUSE.md).

## Limitaciones y próximos pasos

La beta termina después de **unas 1.800 unidades de vídeo**, cerca de un minuto con movimiento continuo. Quedan por probar sesiones prolongadas, AMD AMF y Forza Horizon 5. Los siguientes pasos son [sesiones instrumentadas de 5, 15 y 30 minutos](EXTENDED_SESSIONS.md) y validación por modelo, incluida la prueba posterior con AMD.

La compilación M8.1 desde el código fuente superó las 1.980 entregas al renderizador en una sesión de escritorio sin límite artificial. Consulta la [validación física](VALIDATION.md) y la [recuperación de Wi-Fi oculto](NETWORK_BENCHMARK.md).

El código actual permite añadir Sunshine por IPv4, emparejar por PIN, abrir la biblioteca y transmitir con el USB desconectado. Activa el acceso opcional en Settings → Slider y desactiva el inicio automático en los ajustes originales de Xperia PLAY. Ambos ajustes son reversibles. Durante la sesión, el botón Opciones permite cambiar el modo de entrada, desconectar dejando el juego abierto o cerrar explícitamente la aplicación de Sunshine. La APK v0.1.0-beta usa la herramienta de la Mac. Consulta [la validación y los límites de M9](M9_AUTONOMY.md).

Production autónomo ejecuta el reproductor en un proceso privado y puede reanudar el mismo juego al reemplazar un reproductor bloqueado. Mantiene 854×480 a 30 FPS, H.264 SDR, 4 Mbps, cuatro slices, cuatro créditos normales y sesiones sin límite artificial. Consulta [las mediciones de recuperación y estabilidad en Detroit](M9_OPT.md).

## Seguridad y contribuciones

Usa el Xperia con Gingerbread en una LAN de confianza. Mantén Sunshine y ADB fuera de Internet, usa el emparejamiento autenticado y comprueba la suma de la APK. La herramienta guarda la identidad privada en `~/.xperia-remote/sunshine`. Mantén ese directorio, las claves de firma, las credenciales Wi-Fi y los identificadores del dispositivo fuera de los informes.

Abre un [issue](https://github.com/ElimeletCA/xperia-play-remote/issues) con el modelo exacto, firmware, perfil y un resultado reproducible. Si adjuntas registros, elimina los datos privados. Compila y prueba los cambios antes de enviarlos.

Xperia Remote es independiente de Sony, Qualcomm, Moonlight y Sunshine. Consulta [GPL-3.0](LICENSE) y las [atribuciones de terceros](THIRD_PARTY_NOTICES.md).
