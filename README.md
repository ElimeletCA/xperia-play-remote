# Xperia Play Legacy Revival

Investigación para reutilizar un Sony Ericsson Xperia Play con el táctil principal averiado según su propietario. El objetivo principal es jugar Forza Horizon 5 por la red local, con Windows 11 y la RX 6800 como anfitrión y el Xperia como consola portátil con sus controles originales. El proyecto también estudia usos que funcionan con requisitos mucho menores, como un mando por red y un banco de pruebas de entradas.

**Estado al 3 de diciembre de 2026.** El Xperia ya responde por ADB en Android. Se identificó como R800x con Android 2.3.3 (API 10), compilación 3.0.1.E.0.88 y ABI ARMv7. El firmware contiene la pila Qualcomm H.264. Los dos pads del mando registraron movimiento simultáneo. Sunshine Desktop ya entregó vídeo H.264 a la superficie del Xperia. La cadencia de LCD y la latencia interactiva siguen pendientes. El objetivo inicial es 640 × 360, 30 FPS y 1–2 Mbps. Coste estimado US$0 con los equipos y la red disponibles.

| Documento | Contenido |
|---|---|
| [DEVICE_STATUS.md](DEVICE_STATUS.md) | Acceso obtenido, incógnitas, rutas de recuperación y pruebas de lectura |
| [HARDWARE_AUDIT.md](HARDWARE_AUDIT.md) | Componentes, controladores y verificación física |
| [OS_RESEARCH.md](OS_RESEARCH.md) | Android, ROM y Linux para esta plataforma |
| [STREAMING_FEASIBILITY.md](STREAMING_FEASIBILITY.md) | Forza, clientes, perfiles, arquitectura y métricas |
| [PROJECT_IDEAS.md](PROJECT_IDEAS.md) | Ranking y evaluación de 18 propuestas |
| [ROADMAP.md](ROADMAP.md) | Dependencias, criterios de avance y autorizaciones |
| [SOURCES.md](SOURCES.md) | Documentación, código, versiones y evidencia histórica |
| [diagnostics/](diagnostics/) | Resultados del host, depurados de identificadores privados |

En los informes, **observado** indica una medición de esta sesión, **reportado** indica un dato del propietario, **documentado** indica evidencia externa y **estimado** indica una hipótesis o un presupuesto para una prueba futura. Fase de diagnóstico e investigación, con Android y los datos del teléfono intactos. El proyecto permanece local.

La prueba local H.264 verificó el uso de VIDC en seis archivos, hasta 720p60 de entrada. La cadencia de salida permanece pendiente. [Banco multimedia](MEDIA_BENCHMARK.md)

**M2.** [Cadencia visible](DISPLAY_CADENCE.md) · [Wi-Fi y recepción HTTP](NETWORK_BENCHMARK.md) · [Arquitectura mínima API 10](CLIENT_ARCHITECTURE.md)

**M3.** Xperia Remote está instalada y recibió H.264 en vivo por Wi‑Fi. [APK e implementación](CLIENT_PROTOTYPE.md) · [Métricas](STREAMING_METRICS.md)

**M4.** [Backend Qualcomm directo y preparación de Sunshine](BACKEND_OMX_M4.md) · [APK M4](artifacts/xperia-remote-m4.apk)

**M5.** [Sunshine Desktop y desglose de latencia Qualcomm](M5_SUNSHINE.md) · [APK M5](artifacts/xperia-remote-m5.apk)

**M6.** [Cadencia Sunshine, cinco perfiles y mando Xbox](M6_STREAMING.md) · [APK M6](artifacts/xperia-remote-m6.apk)

**M7.** [Causa del buffering y vídeo interactivo](LATENCY_ROOT_CAUSE.md) · [APK M7](artifacts/xperia-remote-m7.apk)
