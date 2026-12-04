# Hoja de ruta y autorizaciones

## 1. Conexión recuperada

ADB identifica el teléfono como R800x con Android 2.3.3 y ARMv7. La línea base de memoria, batería y almacenamiento está archivada. El kernel registra el teclado de juego, los pads y el frontal. Si se pierde de nuevo la enumeración, volver a probar el cable de datos y comparar el VID:PID sin cambiar el modo de arranque. [Registro de esta unidad](DEVICE_STATUS.md)

**Próximo paso.** Los seis clips autorizados ya se abrieron con Qualcomm VIDC y se eliminaron. Medir el contador visible a 480p30 con una cámara disponible. Activar el Wi‑Fi queda para una prueba de red autorizada. [Banco multimedia](MEDIA_BENCHMARK.md)

## 2. Aislar el vídeo y verificar PC

- En Windows, con autorización para instalar o configurar software, validar Forza en uso local, Sunshine/AMF y salida de audio. Probar Moonlight en la Mac para verificar captura y negociación sin las limitaciones del Xperia. Usar x360 para comprobar que la edición instalada reconoce un mando y que la sesión reconecta.
- Con autorización para transferir contenido o abrir un stream, probar primero clips H.264 con movimiento y marcas de cuadro en el reproductor ya disponible. Empezar con 426 × 240 y seguir hasta 640 × 360. Registrar codec, tiempos, memoria, audio, temperatura y estabilidad. Si falla localmente, investigar el bitstream y el decoder antes de la ruta de red.
- Elegir cliente por Android real. API 21 o superior permite probar Moonlight v12.2. API 16–20 permite probar v12.1. API 9–10 exige un ensayo de reproductor/Stagefright y pads nativos previo a cualquier decisión de desarrollar un cliente. Probar la opción compatible solo con autorización para instalarla.
- Medir LAN y latencia botón a fotón. Pasar de escritorio o patrón de movimiento a Forza a 360p30. Si se sostienen 30 FPS por 10 minutos, el audio permanece estable y los p50/p95 cumplen las metas de la evaluación, probar 480p30. Probar 480p60 únicamente después de obtener una línea base estable. Registrar caídas, sesiones que se corten, reanudación y comportamiento al soltar los controles. [Metas de rendimiento](STREAMING_FEASIBILITY.md#latencia-ram-red-y-audio)

## 3. Elegir proyecto según el resultado

| Evidencia obtenida | Camino |
|---|---|
| Vídeo estable, mando usable y API compatible | Cliente existente. Probar integración Xperia con un parche pequeño si la aplicación no interpreta los pads. |
| H.264 acelerado y control nativo observados, pero Android demasiado antiguo | Prototipo acotado para validar codec y entrada con Android existente. Elegir entre portar Moonlight o desarrollar un cliente acotado después de esta medición. |
| Vídeo inestable pero mando operativo | Mando LAN y medición de entradas. Telemetría de Forza como proyecto paralelo si la LCD funciona. |
| LCD operativa y pads o teclas parciales | Control OBS, edición, accesibilidad o lectura navegable por botones. |
| Fallo físico confirmado de datos y sin vía de navegación | Mantener la fase de software en espera. La inspección interna o reparación es un proyecto independiente sujeto a autorización. |
| Interés posterior en Linux | Investigar arranque de referencia para la variante y hacer trabajo de placa fuera del teléfono antes de evaluar pruebas en el único ejemplar. |

## Qué requiere autorización

- Activar depuración, aprobar la clave RSA de la Mac, cambiar ajustes persistentes del Xperia o conectarlo a una red nueva.
- Copiar clips o binarios al teléfono, instalar un APK, usar una herramienta que cargue un servidor temporal, emparejar un cliente de streaming o usar el teléfono para generar tráfico activo de prueba.
- Instalar/configurar Sunshine, un driver de mando virtual o un receptor en Windows y lanzar una sesión que cambie su configuración.
- Reiniciar o cambiar modo de arranque. Si alguna vez hiciera falta, se pediría permiso por separado para cualquier prueba futura del bootloader o recovery. Desbloqueo, root mediante exploits, borrado, cambios de particiones, flasheo y firmware están fuera del alcance de esta fase.

Coste objetivo de las fases de acceso y prueba LAN: **US$0**, condicionado a que el cable, puertos, equipo y backend de mando existentes sirvan. El VPS y cualquier licencia opcional quedan fuera del camino crítico. Los riesgos que deciden el proyecto son el acceso físico, la disponibilidad de un codec con baja latencia, el jitter y los pads en el firmware real.

**Siguiente prueba M2.** Grabar físicamente los dos clips 480p con el iPhone a 120/240 FPS, comprobar la cadencia con su contador y, tras ello, probar una APK mínima en API 10 si se autoriza. [Cadencia](DISPLAY_CADENCE.md) · [Red](NETWORK_BENCHMARK.md) · [Cliente](CLIENT_ARCHITECTURE.md)

**Siguiente hito después de M3.** Alimentar H.264 con timestamps desde una cola de 1–2 unidades de acceso hacia el nodo Qualcomm ya probado por Binder. Instrumentar entrega y devolución de buffers y contrastar con una sonda de sincronización RTSP/RTCP para distinguir coste de transporte y de decoder. [Implementación](CLIENT_PROTOTYPE.md) · [Resultados](STREAMING_METRICS.md)

**Siguiente prueba después de M5.** Confirmar NVENC y el mando virtual en Windows. Medir la cola posterior a FBD con orden de decodificación Qualcomm y buscar reducirla conservando los 30 cuadros/s. [Resultados M5](M5_SUNSHINE.md)

**Siguiente prueba después de M6.** Mantener 854×480 a 30 FPS, 4 Mbps y cuatro slices para las pruebas de interacción en QSV. Reducir el tiempo ETB→FBD sin perder cuadros y repetir el A/B con AMF cuando esté disponible el PC RX 6800. [Resultados M6](M6_STREAMING.md)

**Siguiente prueba después de M7.** Reducir la cola previa a ETB y repetir el perfil de cuatro créditos con AMD AMF cuando esté disponible el PC RX 6800. [Evidencia M7](LATENCY_ROOT_CAUSE.md)
