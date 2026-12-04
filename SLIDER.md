# Xperia Play slider / Deslizador de Xperia Play

## English

On the stock R800x, the `keypad-zeus` input device advertises `EV_SW/SW_LID`. Its node belongs to `root:input` with mode `0660`. Two physical close/open cycles produced values `1` on close and `0` on open. Android rotated between portrait and landscape, and ActivityManager confirmed that opening from Home brought the Sony launcher to the foreground. An ADB shell diagnostic alone does not establish access for an ordinary APK.

The stock game launcher is `com.sonyericsson.semcsuite/.app.PSSuiteActivity`. Firmware inspection found `DeviceOpenService` listening for `android.intent.action.CONFIGURATION_CHANGED` at runtime and reading `Configuration.hardKeyboardHidden`. It checks the home activity, keyguard and the launch preference `slide_open`. The package registers the settings action `com.sonyericsson.semcsuite.SETTINGS`. The value of `ro.semc.dashboard.sliderlaunch` on the tested handset is `false`; this firmware property is separate from the launcher preference.

A candidate for Xperia Remote is an opt-in, dynamically registered configuration listener with an initial state snapshot and a closed-to-open transition check. Validate delivery while Xperia Remote is in the background, lockscreen behavior and session preservation on the R800x before shipping it. The Sony preference remains under Sony's settings. The catalog checks package metadata including `xperiaplay_content` and `xperiaplayoptimized_content`, with branches restricted to system applications and a package whitelist. Adding a manifest flag alone has no confirmed catalog path for this APK.

## Español

En el R800x original, `keypad-zeus` anuncia el interruptor `EV_SW/SW_LID`. Su nodo pertenece a `root:input` con modo `0660`. Dos ciclos físicos dieron `1` al cerrar y `0` al abrir. Android cambió entre vertical y horizontal, y ActivityManager confirmó que al abrir desde Inicio se mostró el lanzador de Sony. La observación por ADB no confirma acceso para una APK normal.

El lanzador del firmware es `com.sonyericsson.semcsuite/.app.PSSuiteActivity`. Su `DeviceOpenService` registra en ejecución un receptor de `android.intent.action.CONFIGURATION_CHANGED` y consulta `Configuration.hardKeyboardHidden`. También comprueba la pantalla de inicio, el bloqueo y la preferencia `slide_open`. El paquete registra la acción de ajustes `com.sonyericsson.semcsuite.SETTINGS`. En el teléfono probado, la propiedad de firmware `ro.semc.dashboard.sliderlaunch` vale `false` y es independiente de la preferencia del lanzador.

La vía candidata es un receptor de configuración opcional que lea el estado inicial y responda al cambio de cerrado a abierto. Falta probar la entrega en segundo plano, el bloqueo de pantalla y la conservación de una partida en el R800x. La preferencia original sigue en los ajustes de Sony. El catálogo comprueba metadatos como `xperiaplay_content` y `xperiaplayoptimized_content`, con ramas restringidas a aplicaciones del sistema y una lista de paquetes. Sigue sin verificarse una vía de catálogo para esta APK mediante el manifest.

## M9 background observation / Observación en segundo plano

On the R800x, a normal APK received both configuration changes while Android Home had focus. The measured field was `navigationHidden`: `2` when closed and `1` when open. `hardKeyboardHidden` stayed at `2`. The Sony launcher also handles the navigation field in its service.

En el R800x, una APK normal recibió ambos cambios de configuración mientras Inicio de Android tenía el foco. El campo que cambió fue `navigationHidden`: `2` al cerrar y `1` al abrir. `hardKeyboardHidden` se mantuvo en `2`. El servicio de Sony también consulta el campo de navegación.

To change Sony's separate preference, open Xperia PLAY, press Android Menu, choose **Settings** and toggle **Automatic start**. On the Spanish UI the labels are **Ajustes** and **Inicio automático**. The `com.sonyericsson.semcsuite.SETTINGS` action opens theme settings.

Para cambiar la preferencia de Sony, abre Xperia PLAY, pulsa Menú de Android, selecciona **Ajustes** y cambia **Inicio automático**. La acción `com.sonyericsson.semcsuite.SETTINGS` abre los ajustes de tema.

With Sony Automatic start disabled and **Settings → Slider → Open Xperia Remote** selected, opening the physical slider from unlocked Android Home opened the Xperia Remote server list. The service checks the home activity and keyguard before launching. To revert, choose **Keep Sony behavior** in Xperia Remote and re-enable **Automatic start** in Sony's settings. Reboot and in-session edge cases remain unverified.

Con **Inicio automático** de Sony desactivado y **Settings → Slider → Open Xperia Remote** seleccionado, abrir el deslizador desde Inicio con el teléfono desbloqueado mostró la lista de servidores de Xperia Remote. El servicio solo intenta abrir la app desde Inicio y comprueba el bloqueo. Para revertirlo, elige **Keep Sony behavior** en Xperia Remote y vuelve a activar **Inicio automático** en los ajustes de Sony. Quedan pendientes las pruebas tras reinicio y durante una sesión activa.
