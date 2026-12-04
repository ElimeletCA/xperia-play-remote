# M9 autonomous client / Cliente autónomo M9

## Development build / Compilación de desarrollo

The landscape app launcher opens a server list with local mDNS discovery and manual IPv4 entry through a directional-pad keyboard. It stores the last server, a client identity and authenticated server certificates in app-private preferences. The on-device pairing flow uses the GameStream SHA-256 PIN exchange and a TLS 1.2+ connection that checks the certificate and exact pinned leaf. The authenticated library opens a game detail dialog with cover art when available. Production is the default and stable remains available. The control-plane code hands the negotiated session directly to the existing Moonlight and Qualcomm paths.

El lanzador horizontal muestra servidores descubiertos mediante mDNS o añadidos por IPv4 con la cruceta. Guarda el último servidor, una identidad del cliente y los certificados autenticados en preferencias privadas. El emparejamiento local usa el intercambio GameStream con SHA-256 y una conexión TLS 1.2 o posterior que valida el certificado y comprueba que coincide con el fijado. La biblioteca autenticada presenta una ficha con carátula cuando está disponible. Production es el perfil predeterminado y stable sigue disponible. La sesión negociada se entrega directamente a los componentes Moonlight y Qualcomm existentes.

For a local streaming session, hold the Android Back key and press Select to open the streaming menu. The client can retry an unexpected production stream interruption twice. The existing ADB setup remains available during development.

En una sesión iniciada desde la app, mantén Atrás de Android y pulsa Select para abrir el menú de streaming. El cliente puede reintentar dos veces si una sesión production se interrumpe inesperadamente. El arranque por ADB sigue disponible durante el desarrollo.

## Installation / Instalación

Build the M9 source with the Moonlight library enabled using [BUILD.md](BUILD.md). Install the signed APK with `adb install -r` and the same signing key as the existing app. Open Xperia Remote from Android. Use the D-pad and Cross to add the server by private IP. Enter the phone-generated pairing PIN in Sunshine, select Desktop or an advertised game, then choose Play.

Compila M9 con la biblioteca Moonlight habilitada siguiendo [BUILD.md](BUILD.md). Instala la APK firmada con `adb install -r` y la misma clave que la app existente. Abre Xperia Remote desde Android. Usa la cruceta y Cruz para añadir la IP privada del servidor. Introduce en Sunshine el PIN mostrado por el teléfono, selecciona Desktop o un juego anunciado y pulsa Play.

## Physical evidence / Evidencia física

Using the approved M8.1 APK and the 1080p AMD host, the user reported excellent image and working gameplay in Final Fantasy VII, with noticeable delay. During that session, measured video latency from access-unit assembly to renderer return reached roughly 0.90–0.92 seconds median and 0.97–1.06 seconds at p95 in sampled windows, while the battery sensor reported 41 °C. These measurements are local to the client and do not measure input-to-display latency.

Con la APK M8.1 aprobada y el servidor AMD a 1080p, el usuario confirmó buena imagen y control funcional en Final Fantasy VII, con retraso perceptible. En las ventanas observadas, el vídeo tardó aproximadamente 0,90–0,92 s de mediana y 0,97–1,06 s en p95 desde el ensamblado de la unidad de acceso hasta el retorno del renderizador. El sensor de batería registró 41 °C. La medición es interna al cliente.

The M9 APK installed on the stock R800x. Adding the server by private IP and entering the phone-generated PIN in Sunshine worked. The phone retrieved the authenticated library and Desktop artwork. With USB physically unplugged, the user pressed Cross on Play and confirmed that Desktop started. The user also confirmed the optional left-pad Y inversion corrected the direction in Windows controller properties.

La APK M9 se instaló en el R800x original. Funcionaron la adición por IPv4 privada y el PIN generado por el teléfono. La app obtuvo la biblioteca autenticada y descargó la carátula de Desktop. Con el USB físicamente desconectado, el usuario pulsó Cruz sobre Play y confirmó que abrió Desktop. También confirmó que la opción de inversión corrigió el eje Y izquierdo en las propiedades del mando de Windows.

Discovery found no candidate on the test LAN. Automatic reconnection after a link failure still needs a physical test. Opening the slider from unlocked Android Home now opens Xperia Remote when configured. Reboot behavior, an active stream, Windows lock-screen behavior and a supervised prolonged session remain pending. Final Fantasy VII is the physical game sample for this milestone.

La búsqueda no encontró candidatos en la LAN de prueba. Aún falta probar físicamente la reconexión tras un corte, el bloqueo de Windows y una sesión prolongada supervisada. La apertura del deslizador desde Inicio con el teléfono desbloqueado ya abre Xperia Remote cuando se configura. Queda probarla tras reiniciar y durante una sesión activa. Final Fantasy VII es la prueba física de juego de esta fase.

The first desktop window after restarting the M8.1 stream measured 288 ms median and 329 ms at p95 with the same production profile. Compare the same game scene after a restart before attributing the improvement to the restart itself. The development Settings screen also offers a reversible left-pad Y inversion. The default and the right pad remain as before.

La primera ventana de escritorio tras reiniciar el stream de M8.1 dio 288 ms de mediana y 329 ms en p95 con el mismo perfil. Falta repetir la misma escena del juego para atribuir la mejora al reinicio. Ajustes de la APK de desarrollo ofrece también una inversión reversible del eje Y del pad izquierdo. El valor predeterminado y el pad derecho conservan el mapeo anterior.

Sunshine artwork endpoint reference / Referencia de carátulas: [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt/blob/master/app/backend/nvhttp.cpp).
