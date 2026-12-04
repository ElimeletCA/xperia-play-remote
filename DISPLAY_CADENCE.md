# M2 · Cadencia visible del Xperia Play

Se generaron y copiaron dos clips de diez segundos, 854 × 480, H.264 Constrained Baseline, YUV420p, sin audio ni B-frames, con GOP de medio segundo. FFprobe verificó 300 cuadros a 30 FPS y 3,13 Mbps, y 600 a 60 FPS y 4,13 Mbps. El recuadro de alta visibilidad contiene un contador de tres dígitos, seguido de la marca temporal de cuatro dígitos en milisegundos. El punto de corte del patrón se mantiene en el mismo lugar para ambas pruebas.

## Captura y análisis

El propietario indicó que no podía grabar en esta sesión. Quedan sin medir cuadros únicos presentados, omisiones, repeticiones, cadencia y regularidad de pantalla. Los FPS de los archivos y los intervalos VIDC de M1 describen aspectos distintos.

Para reanudar, copiar de nuevo los clips, poner el iPhone en cámara lenta a 240 FPS (120 FPS también sirve), llenar el encuadre con el LCD y comenzar antes del lanzamiento ADB. Tomar un vídeo por perfil y conservar el archivo original. Al recibirlos, comprobar FPS y timestamps reales del archivo con ffprobe, leer cada transición del contador e ignorar capturas ambiguas por barrido de pantalla. Calcular cuadros únicos por segundo en la zona central, contar saltos del contador, y medir duración de cada contador mostrado. A 240 FPS corresponden aproximadamente ocho capturas por cuadro de un clip a 30 FPS y cuatro para uno a 60 FPS. Registrar percentiles de intervalo y distinguir pausas repetidas de un único salto. Contabilizar aparte los extremos y las repeticiones debidas al muestreo de la cámara.
