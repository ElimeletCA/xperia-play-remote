# Xperia Play slider / Deslizador de Xperia Play

## English

On the stock R800x, the `keypad-zeus` input device advertises `EV_SW/SW_LID`. Its node belongs to `root:input` with mode `0660`. Two physical close/open cycles produced values `1` on close and `0` on open. Android rotated between portrait and landscape, and ActivityManager confirmed that opening from Home brought the Sony launcher to the foreground. An ADB shell diagnostic alone does not establish access for an ordinary APK.

The stock game launcher is `com.sonyericsson.semcsuite/.app.PSSuiteActivity`. Firmware inspection found `DeviceOpenService` listening for `android.intent.action.CONFIGURATION_CHANGED` at runtime and reading `Configuration.hardKeyboardHidden`. It checks the home activity, keyguard and the launch preference `slide_open`. The package registers the settings action `com.sonyericsson.semcsuite.SETTINGS`. The value of `ro.semc.dashboard.sliderlaunch` on the tested handset is `false`; this firmware property is separate from the launcher preference.

A candidate for Xperia Remote is an opt-in, dynamically registered configuration listener with an initial state snapshot and a closed-to-open transition check. Validate delivery while Xperia Remote is in the background, lockscreen behavior and session preservation on the R800x before shipping it. The Sony preference remains under Sony's settings. The catalog checks package metadata including `xperiaplay_content` and `xperiaplayoptimized_content`, with branches restricted to system applications and a package whitelist. Adding a manifest flag alone has no confirmed catalog path for this APK.

## Español

En el R800x original, `keypad-zeus` anuncia el interruptor `EV_SW/SW_LID`. Su nodo pertenece a `root:input` con modo `0660`. Dos ciclos físicos dieron `1` al cerrar y `0` al abrir. Android cambió entre vertical y horizontal, y ActivityManager confirmó que al abrir desde Inicio se mostró el lanzador de Sony. La observación por ADB no confirma acceso para una APK normal.

El lanzador del firmware es `com.sonyericsson.semcsuite/.app.PSSuiteActivity`. Su `DeviceOpenService` registra en ejecución un receptor de `android.intent.action.CONFIGURATION_CHANGED` y consulta `Configuration.hardKeyboardHidden`. También comprueba la pantalla de inicio, el bloqueo y la preferencia `slide_open`. El paquete registra la acción de ajustes `com.sonyericsson.semcsuite.SETTINGS`. En el teléfono probado, la propiedad de firmware `ro.semc.dashboard.sliderlaunch` vale `false` y es independiente de la preferencia del lanzador.

La vía candidata es un receptor de configuración opcional que lea el estado inicial y responda al cambio de cerrado a abierto. Falta probar la entrega en segundo plano, el bloqueo de pantalla y la conservación de una partida en el R800x. La preferencia original sigue en los ajustes de Sony. El catálogo comprueba metadatos como `xperiaplay_content` y `xperiaplayoptimized_content`, con ramas restringidas a aplicaciones del sistema y una lista de paquetes. Sigue sin verificarse una vía de catálogo para esta APK mediante el manifest.
