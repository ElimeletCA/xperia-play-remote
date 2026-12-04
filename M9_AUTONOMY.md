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

Discovery found no candidate on the test LAN. Automatic reconnection after a link failure still needs a physical test. Opening the slider from unlocked Android Home now opens Xperia Remote when configured. Reboot behavior, an active stream, A supervised prolonged session remains pending. Final Fantasy VII is the physical game sample for this milestone.

La búsqueda no encontró candidatos en la LAN de prueba. Aún falta probar físicamente la reconexión tras un corte y una sesión prolongada supervisada. La apertura del deslizador desde Inicio con el teléfono desbloqueado ya abre Xperia Remote cuando se configura. Queda probarla tras reiniciar y durante una sesión activa. Final Fantasy VII es la prueba física de juego de esta fase.

The first desktop window after restarting the M8.1 stream measured 288 ms median and 329 ms at p95 with the same production profile. Compare the same game scene after a restart before attributing the improvement to the restart itself. The development Settings screen also offers a reversible left-pad Y inversion. The default and the right pad remain as before.

La primera ventana de escritorio tras reiniciar el stream de M8.1 dio 288 ms de mediana y 329 ms en p95 con el mismo perfil. Falta repetir la misma escena del juego para atribuir la mejora al reinicio. Ajustes de la APK de desarrollo ofrece también una inversión reversible del eje Y del pad izquierdo. El valor predeterminado y el pad derecho conservan el mapeo anterior.

Sunshine artwork endpoint reference / Referencia de carátulas: [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt/blob/master/app/backend/nvhttp.cpp).

## Boot and recovery / Reinicio y recuperación

The opt-in slider service starts on Android's boot-completed event. After one authorized physical reboot, we verified that the service started before the app was opened and that opening the slider from unlocked Home displayed the server selector. Wi-Fi was off after this boot. Turning it on in Android Settings reconnected to the saved hidden profile without entering the password again.

El servicio opcional del deslizador inicia al completar el arranque de Android. Tras un reinicio físico autorizado, comprobamos que el servicio se inició antes de abrir la app y que el deslizador mostró el selector desde Inicio con el equipo desbloqueado. El Wi-Fi estaba apagado después de ese arranque. Al activarlo en Ajustes, volvió a conectarse al perfil oculto guardado sin introducir la contraseña.

The development build also retains the authenticated server certificate by server UUID. It will accept a new private IP for an already paired server only after the server presents the pinned certificate over TLS and confirms the UUID and pairing. IP changes require physical validation. The selector periodically checks saved addresses for availability while visible.

La compilación de desarrollo también conserva el certificado autenticado por UUID. Acepta una nueva IP privada para un servidor ya emparejado solo después de comprobar por TLS el certificado fijado, el UUID y el emparejamiento. El cambio de IP queda pendiente de validación física. El selector comprueba periódicamente la disponibilidad de las direcciones guardadas mientras está visible.

## Windows session checks / Pruebas de sesión de Windows

| Scenario / Escenario | Physical result / Resultado físico |
|---|---|
| Signed in and unlocked / Sesión iniciada y desbloqueada | Desktop streaming and controller input confirmed / Vídeo del escritorio y mando confirmados |
| Signed in, locked with Win + L / Sesión iniciada, bloqueada con Win + L | Lock screen visible and D-pad response confirmed / Pantalla de bloqueo visible y respuesta a la cruceta confirmada |
| Fresh boot before sign-in / Arranque antes de iniciar sesión | Video and controller response confirmed by the tester / Vídeo y respuesta del mando confirmados por el usuario |

Sunshine's Windows capture backend and service configuration can affect access to the sign-in screen. A reachable server-info endpoint establishes network reachability only. A physical check needs separate observations for video and input. Use normal Windows authentication locally when testing remote interaction is unavailable. [Sunshine capture configuration](https://docs.lizardbyte.dev/projects/sunshine/v2026.906.222525/md_docs_2configuration.html?lng=ja)

El backend de captura y la configuración del servicio Sunshine pueden afectar el acceso a la pantalla de inicio de sesión. Que responda la información del servidor confirma conectividad. Para validar el acceso físico hay que observar por separado el vídeo y las entradas. Si la interacción remota no está disponible, se puede desbloquear Windows localmente con su autenticación habitual. [Configuración de captura de Sunshine](https://docs.lizardbyte.dev/projects/sunshine/v2026.906.222525/md_docs_2configuration.html?lng=ja)

The production profile was physically verified with AMD AMF and previously with Intel Quick Sync. The client receives standard H.264 SDR from Sunshine and does not select the vendor encoder. NVIDIA NVENC has not been physically confirmed on this project.

El perfil production se verificó físicamente con AMD AMF y antes con Intel Quick Sync. El cliente recibe H.264 SDR estándar de Sunshine y no elige el codificador del servidor. Falta una confirmación física con NVIDIA NVENC.

The Xperia's latest physical search returned no automatic result on the test LAN. The same host announced `_nvstream._tcp.local` and replied to a multicast query from the Mac. This isolates the symptom to discovery from the handset or its Wi-Fi path. Selecting the saved address still worked after reboot with USB disconnected. A revised build binds the query to the Wi-Fi interface and remains pending a handset retest.

La última búsqueda física del Xperia no encontró el servidor en la LAN de prueba. Desde la Mac, el mismo servidor anunció `_nvstream._tcp.local` y respondió a una consulta multicast. El síntoma queda acotado al descubrimiento desde el Xperia o a su trayecto Wi-Fi. Seleccionar la dirección guardada siguió funcionando después del reinicio, con el USB desconectado. Se compiló una revisión que vincula las consultas a la interfaz Wi-Fi y queda pendiente repetir la prueba en el teléfono.

## Sunshine game shortcut / Acceso directo de Sunshine

For the Steam edition of Final Fantasy VII Remake Intergrade, add an entry in Sunshine under **Applications**. Set the name to **Final Fantasy VII Remake Intergrade**, add `steam://rungameid/1462040` under **Detached Commands**, and leave **Command** and **Working Directory** blank. Reopen the server library on Xperia Remote after saving it. If another app is still active, stop it in Sunshine before starting the game entry.

Para la edición de Steam, añade **Final Fantasy VII Remake Intergrade** en **Applications** de Sunshine. Usa `steam://rungameid/1462040` en **Detached Commands** y deja vacíos **Command** y **Working Directory**. Guarda y vuelve a abrir la biblioteca del servidor en Xperia Remote. Si sigue activa otra aplicación, ciérrala en Sunshine antes de lanzar el juego. [Ejemplos de Sunshine](https://docs.lizardbyte.dev/projects/sunshine/latest/md_docs_2app__examples.html) · [Ficha de Steam](https://store.steampowered.com/app/1462040/)
