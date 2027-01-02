<!--
METADATOS DEL DOCUMENTO
Nombre: `README.md`
Fecha de creación: `2026-09-10`
Descripción: Presentación pública, alcance e instrucciones de PowerScreen para la Creality K1C.
Proyecto: `PowerScreen`
Última modificación: `2027-01-02`
-->

<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/powerscreen-logo-dark.svg" />
    <img src="docs/images/powerscreen-logo-light.svg" alt="PowerScreen" width="460" />
  </picture>
  <br /><br />
</div>

<div align="center">
  <a href="https://github.com/borferkic/K1C-CFS-POWER-SCREEN/releases/latest"><img src="https://img.shields.io/github/v/release/borferkic/K1C-CFS-POWER-SCREEN?style=flat-square&color=2ea44f" alt="Latest release" /></a>
  <a href="https://github.com/borferkic/K1C-CFS-POWER-SCREEN/releases"><img src="https://img.shields.io/github/downloads/borferkic/K1C-CFS-POWER-SCREEN/total?style=flat-square&color=555" alt="Downloads" /></a>
  <img src="https://img.shields.io/badge/Printer-Creality%20K1C-0078D6?style=flat-square" alt="Printer: Creality K1C" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPL--3.0%20%2B%20PowerUI%20NC-blue?style=flat-square" alt="License: GPL-3.0 + PowerUI non-commercial" /></a>
</div>

[English](#english) | [Español](#espanol)

---

<a name="english"></a>

# K1C CFS POWER SCREEN

This is a personal modification of PowerScreen focused exclusively on the Creality K1C. It keeps the touch interface base for Klipper/Moonraker and adds features specific to the CFS workflow and manual filament changes.

## Scope

This repository is intended only for:

- Creality K1C.
- The original K1C screen.
- MIPS builds compatible with K1C hardware.
- Custom CFS macros and scripts.

There are no builds, instructions, or support for Android, Raspberry Pi, `PowerScreenDroid`, or other printer models.

## Screenshots

![PowerScreen interface overview: Home, Print Status, Filament, Movement, Bed Mesh, Fine Tune, System, Power Update, Fans, Wi-Fi, Calibrations, Settings and Files](screenshots/GITSCREEN.png)

## Installation / Update on a K1C

> [!TIP]
> **The best way to install PowerScreen, and to have everything working correctly, is with the [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script).** It also installs Moonraker, Fluidd and the macros that the screen uses.

PowerScreen is installed from an SSH shell on the printer while logged in as `root`, either with the [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script) (recommended) or directly with the PowerScreen installer. Do not install while printing, heating, homing, or running a calibration.

> [!IMPORTANT]
> PowerScreen replaces the Creality touch screen. Installing it **disables** the Creality screen (`Monitor`, `display-server`) and the Creality services: Creality Cloud, Creality Print LAN connection and OTA firmware updates. Everything is backed up and restored if PowerScreen is removed. The installer shows this warning and asks for confirmation before changing anything.

### Requirements

- A Creality K1C with SSH access enabled and reachable on the local network.
- Internet access from the printer to GitHub.
- Moonraker running on the printer.
- The root password of the printer.

The only supported package is `powerscreen-k1c.tar.gz`, the MIPS Z-Bolt package for the K1C.

### 1. Connect to the printer

Connect to the printer through SSH as `root`:

```sh
ssh -p 22 root@YOUR_K1C_IP
```

All remaining commands in this section must be executed inside the printer shell.

Verify the platform and available space:

```sh
uname -m
df -h /usr/data
```

The K1C must report `mips`.

### 2. Install PowerScreen

#### Option A — with the CFS Power Script (recommended)

Install and open the [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script) as described in its README, then select:

```text
[Customize & PowerScreen] Menu → 1) Install PowerScreen
```

The script shows the warning above, asks for confirmation and asks which build to install (`stable` or `nightly`). It then runs the PowerScreen installer without further questions.

#### Option B — with the PowerScreen installer

Download only the installer (there is no need to clone this repository) and run it:

```sh
wget --no-check-certificate -O /tmp/powerscreen-installer.sh https://raw.githubusercontent.com/borferkic/K1C-CFS-POWER-SCREEN/main/installer.sh
sh /tmp/powerscreen-installer.sh
```

The installer shows the warning, asks for confirmation and asks which build to install. The build can also be passed as an argument:

```sh
sh /tmp/powerscreen-installer.sh stable
sh /tmp/powerscreen-installer.sh nightly
```

#### What the installer does

- Downloads `powerscreen-k1c.tar.gz` from this repository's GitHub Releases (the latest stable release, or the latest nightly pre-release) and extracts it under `/usr/data/powerscreen`.
- Backs up the original Creality files in `/usr/data/powerscreen-backup` and disables the Creality screen and services.
- Configures the service, the Klipper modules and the PowerScreen macros.
- Registers PowerScreen in Moonraker's Update Manager so it appears in Fluidd. The registered repository is `borferkic/K1C-CFS-POWER-SCREEN`.
- Saves the chosen build as the update channel, restarts Klipper and starts PowerScreen.

### 3. Update PowerScreen

Updates do not require running the installer again:

- On the printer screen: **Settings → Power Update**. The update channel (`Nightly` or `Stable`) can be changed there.
- In Fluidd: **Settings → Software Updates**.

### 4. Remove PowerScreen

- With the CFS Power Script: `[Customize & PowerScreen] Menu → 2) Remove PowerScreen`.
- Manually, to restore the Creality screen and services:

```sh
sh /usr/data/powerscreen/reinstall-creality.sh
```

It is recommended to restart the printer after removing PowerScreen.

## Features

- **Print status:** progress, time left, layers and thumbnail, a summary when the print ends, and `Exclude objects`.
- **Files:** printer and USB files, timelapses and print history. When the [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script) macros are installed, a window asks for the bed mesh (`Off`, `Adaptive` or `Full`) and the adaptive purge line before each print.
- **Power loss:** when the printer starts after a print was cut, the screen asks to continue it or discard it. Continue only if the part is still in place and the bed has not moved.
- **Filament:** load, unload, extrude and retract with a temperature per material. Load and Resume warn when there is no filament in the toolhead.
- **CFS:** its four slots, with the material and color of each one, which can be edited from the screen.
- **Temperature, fans, LED and movement** control.
- **Camera:** turned on and off from the title bar.
- **Fine Tune:** speed, flow, Z-offset and Pressure Advance.
- **Calibrations:** Bed Mesh, Input Shaper, Belts / Shake, PID Tune and velocity and acceleration limits.
- **TMC Metrics:** current, temperature limit and state of each motor driver, read only.
- **Console and macros.**
- **Klipper errors:** the reason when Klipper stops, with a button to restart the firmware, and a notice when a command fails.
- **Power Update:** updates PowerScreen and the CFS Power Script from the screen.
- **[PowerUI](https://github.com/borferkic/PowerUI)** visual theme on every screen, created by Boris Fernández (Boris SdK) and based on [shadcn/ui](https://github.com/shadcn-ui/ui). Its design guidelines and implementation instructions live in the [PowerUI](https://github.com/borferkic/PowerUI) repository.

## Manual filament change

The `Change filament` button of Filament opens a full-screen window, adapted to the K1C screen, with three numbered steps. It also shows the nozzle temperature (actual / target, state and progress bar), a `Cancel print` button and an X that closes it at once, without waiting for Klipper.

1. **Unload** (`PS_UNLOAD_FILAMENT`): cuts the filament and pulls it out cold, without heating the nozzle.
   - The cut uses the cutter X position and speed of the `[box]` section of `box.cfg` (`cut_pos_x`, `cut_velocity`), so it hits as softly as the CFS's own cut. If those values are missing it falls back to X42 and 8000 mm/min. The Y of the cut is `cut_pos_y` + `cut_pos_offset` (Y224.1), the same as the CFS.
   - The bed lowers at 10 mm/s (`F600`) before cutting or loading, the speed the CFS module uses.
2. **Load** (`PS_LOAD_FILAMENT`): heats the nozzle, purges 100 mm and wipes it. With a paused print it uses the print temperature, and then waits at 10 °C under it.
3. **Resume** (`PS_RESUME`): heats to the print temperature, purges 5 mm in the purge tray, leaves the tray in a straight line and resumes the print.

`Cancel print` (`PS_CANCEL`) cancels with `CANCEL_PRINT`.

> [!IMPORTANT]
> **The nozzle stays in the purge tray after `PS_LOAD_FILAMENT`.** The factory `RESUME` goes to the print position in one straight X, Y and Z move, so from the tray it would cross the brush in a diagonal and could hit it. Resume with the **Resume** button of the manual filament change window (`PS_RESUME`), the **Resume** button of Print Status or `PS_RESUME_PRINT`; all of them leave the tray in a straight line first. `PS_CANCEL` does the same before cancelling.
>
> **Do not resume with a plain `RESUME` (Fluidd or the console) while the nozzle is in the purge tray.** Use `PS_RESUME_PRINT` there. Keep a hand near the emergency stop the first time you try it.

## Pending work

Internal change logs, pending work and release history are kept in private project documentation outside the public repository.

## Support the project

If this project is useful to you, you can support its development through [PayPal](https://paypal.me/borissdk).

## Credits and thanks

This repository is maintained as K1C CFS POWER SCREEN and contains project-specific modifications for the Creality K1C.

The projects and resources used by the original foundation are also acknowledged:

- [GuppyScreen](https://github.com/ballaswag/guppyscreen) — native touchscreen UI for Klipper/Moonraker, created by [ballaswag](https://github.com/ballaswag).
- [shadcn/ui](https://github.com/shadcn-ui/ui) — created by [shadcn](https://github.com/shadcn) (MIT); thank you for its UI guidelines, which made it possible to build PowerUI.
- [Lucide](https://lucide.dev/) — general line icons.
- [LVGL](https://github.com/lvgl/lvgl)
- [Z-Bolt Icons](https://github.com/Z-Bolt/OctoScreen)
- [k1-discovery](https://github.com/ballaswag/k1-discovery) — MIPS toolchain and compatible `curl` helper used by the K1C workflow; thanks to `ballaswag`.
- [Moonraker](https://github.com/Arksine/moonraker)
- [KlipperScreen](https://github.com/KlipperScreen/KlipperScreen)
- [Fluidd](https://github.com/fluidd-core/fluidd)
- [Klippain Shake&Tune](https://github.com/Frix-x/klippain-shaketune)

### AI assistance

Part of this project was developed with the help of Claude (Anthropic): roughly 30% of the QA work, the performance tests and simulations, and about 60% of the documentation writing. Design decisions, code review, and testing on the printer were done by the author.

## License and credits

- **Source code:** GNU GPL-3.0 (see [LICENSE](LICENSE)). PowerScreen is a modification of [GuppyScreen](https://github.com/ballaswag/guppyscreen) by ballaswag.
- **[PowerUI](https://github.com/borferkic/PowerUI)** (design system, visual guide, mockups, line icons and theme) was structured, created and standardized for 3D printing by **Boris Fernández (Boris SdK)**. It is intended for **Creality K1 series** printers with root access, is free to use by people and **not for commercial purposes** (use by companies for commercial purposes requires the author's permission). Keep the credit when you reuse it (see [NOTICE.md](NOTICE.md) and [LICENSE-POWERUI.md](LICENSE-POWERUI.md)).
- [PowerUI](https://github.com/borferkic/PowerUI) is based on [shadcn/ui](https://github.com/shadcn-ui/ui) by [shadcn](https://github.com/shadcn) (MIT).

---

<a name="espanol"></a>

# K1C CFS POWER SCREEN

Esta es una modificación personal de PowerScreen orientada exclusivamente a la Creality K1C. Mantiene la base de la interfaz táctil para Klipper/Moonraker y añade características específicas para el flujo CFS y el cambio manual de filamento.

## Alcance

Este repositorio está destinado únicamente a:

- Creality K1C.
- Pantalla original de la K1C.
- Compilación MIPS compatible con el hardware de la K1C.
- Macros y scripts personalizados para CFS.

No se incluyen builds, instrucciones ni soporte para Android, Raspberry Pi, `PowerScreenDroid` u otros modelos de impresora.

## Capturas de pantalla

![Vista general de la interfaz de PowerScreen](screenshots/GITSCREEN.png)

## Instalación / actualización en una K1C

> [!TIP]
> **La mejor forma de instalar PowerScreen, y de que todo funcione correctamente, es con el [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script).** También instala Moonraker, Fluidd y las macros que usa la pantalla.

PowerScreen se instala desde una consola SSH de la impresora iniciada como `root`, con el [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script) (recomendado) o directamente con el instalador de PowerScreen. No instales mientras la impresora esté imprimiendo, calentando, haciendo homing o ejecutando una calibración.

> [!IMPORTANT]
> PowerScreen sustituye la pantalla táctil de Creality. Al instalarlo se **desactivan** la pantalla de Creality (`Monitor`, `display-server`) y los servicios de Creality: Creality Cloud, la conexión LAN de Creality Print y las actualizaciones de firmware OTA. Todo se respalda y se restaura si se quita PowerScreen. El instalador muestra este aviso y pide confirmación antes de cambiar nada.

### Requisitos

- Una Creality K1C con SSH habilitado y accesible desde la red local.
- Acceso a Internet desde la impresora hacia GitHub.
- Moonraker ejecutándose en la impresora.
- La contraseña root de la impresora.

El único paquete compatible es `powerscreen-k1c.tar.gz`, el paquete MIPS Z-Bolt para la K1C.

### 1. Conectarse a la impresora

Conéctate a la impresora mediante SSH como `root`:

```sh
ssh -p 22 root@IP_DE_TU_K1C
```

Todos los comandos restantes de esta sección deben ejecutarse dentro de la consola de la impresora.

Verifica la plataforma y el espacio disponible:

```sh
uname -m
df -h /usr/data
```

La K1C debe responder `mips`.

### 2. Instalar PowerScreen

#### Opción A — con el CFS Power Script (recomendada)

Instala y abre el [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script) como se indica en su README y selecciona:

```text
[Customize & PowerScreen] Menu → 1) Install PowerScreen
```

El script muestra el aviso anterior, pide confirmación y pregunta qué versión instalar (`stable` o `nightly`). Después ejecuta el instalador de PowerScreen sin más preguntas.

#### Opción B — con el instalador de PowerScreen

Descarga solo el instalador (no hace falta clonar este repositorio) y ejecútalo:

```sh
wget --no-check-certificate -O /tmp/powerscreen-installer.sh https://raw.githubusercontent.com/borferkic/K1C-CFS-POWER-SCREEN/main/installer.sh
sh /tmp/powerscreen-installer.sh
```

El instalador muestra el aviso, pide confirmación y pregunta qué versión instalar. La versión también se puede indicar como argumento:

```sh
sh /tmp/powerscreen-installer.sh stable
sh /tmp/powerscreen-installer.sh nightly
```

#### Qué hace el instalador

- Descarga `powerscreen-k1c.tar.gz` desde las GitHub Releases de este repositorio (la última release estable o la última nightly) y lo extrae en `/usr/data/powerscreen`.
- Respalda los archivos originales de Creality en `/usr/data/powerscreen-backup` y desactiva la pantalla y los servicios de Creality.
- Configura el servicio, los módulos de Klipper y las macros de PowerScreen.
- Registra PowerScreen en el Update Manager de Moonraker para que aparezca en Fluidd. El repositorio registrado es `borferkic/K1C-CFS-POWER-SCREEN`.
- Guarda la versión elegida como canal de actualización, reinicia Klipper y arranca PowerScreen.

### 3. Actualizar PowerScreen

Las actualizaciones no requieren volver a ejecutar el instalador:

- En la pantalla de la impresora: **Settings → Power Update**. Ahí también se puede cambiar el canal (`Nightly` o `Stable`).
- En Fluidd: **Settings → Software Updates**.

### 4. Quitar PowerScreen

- Con el CFS Power Script: `[Customize & PowerScreen] Menu → 2) Remove PowerScreen`.
- Manualmente, para restaurar la pantalla y los servicios de Creality:

```sh
sh /usr/data/powerscreen/reinstall-creality.sh
```

Se recomienda reiniciar la impresora después de quitar PowerScreen.

## Funcionalidades

- **Estado de impresión:** progreso, tiempo restante, capas y miniatura, un resumen al terminar y `Exclude objects` para excluir objetos.
- **Archivos:** archivos de la impresora y del USB, timelapses e historial de impresiones. Si están instaladas las macros del [CFS Power Script](https://github.com/borferkic/K1C-CFS-Power-Script), antes de cada impresión una ventana pregunta por la malla de la cama (`Off`, `Adaptive` o `Full`) y la línea de purga adaptativa.
- **Corte de luz:** si la impresora se enciende después de una impresión cortada, la pantalla pregunta si continuarla o descartarla. Continúa solo si la pieza sigue en su sitio y la cama no se ha movido.
- **Filamento:** carga, descarga, extrusión y retracción con una temperatura por material. Load y Resume avisan si no hay filamento en el cabezal.
- **CFS:** sus cuatro ranuras, con el material y el color de cada una, que se pueden editar desde la pantalla.
- Control de **temperaturas, ventiladores, LED y movimiento**.
- **Cámara:** se enciende y se apaga desde la barra de título.
- **Fine Tune:** velocidad, flujo, Z-offset y Pressure Advance.
- **Calibraciones:** Bed Mesh, Input Shaper, Belts / Shake, PID Tune y límites de velocidad y aceleración.
- **TMC Metrics:** corriente, límite de temperatura y estado del controlador de cada motor, solo de lectura.
- **Consola y macros.**
- **Errores de Klipper:** el motivo cuando Klipper se detiene, con un botón para reiniciar el firmware, y un aviso cuando falla un comando.
- **Power Update:** actualiza PowerScreen y el CFS Power Script desde la pantalla.
- Tema visual **[PowerUI](https://github.com/borferkic/PowerUI)** en todas las pantallas, creado por Boris Fernández (Boris SdK) y basado en [shadcn/ui](https://github.com/shadcn-ui/ui). Sus lineamientos de diseño y las instrucciones de implementación están en el repositorio [PowerUI](https://github.com/borferkic/PowerUI).

## Cambio manual de filamento

El botón `Change filament` de Filament abre una ventana a pantalla completa, adaptada a la pantalla de la K1C, con tres pasos numerados. También muestra la temperatura de la boquilla (actual / objetivo, estado y barra de progreso), un botón `Cancel print` y una X que la cierra al instante, sin esperar a Klipper.

1. **Unload** (`PS_UNLOAD_FILAMENT`): corta el filamento y lo saca en frío, sin calentar la boquilla.
   - El corte usa la posición X y la velocidad del cortador de la sección `[box]` de `box.cfg` (`cut_pos_x`, `cut_velocity`), así que golpea tan suave como el corte propio del CFS. Si faltan esos valores usa X42 y 8000 mm/min. La Y del corte es `cut_pos_y` + `cut_pos_offset` (Y224.1), la misma que usa el CFS.
   - La cama baja a 10 mm/s (`F600`) antes de cortar o cargar, la velocidad que usa el módulo del CFS.
2. **Load** (`PS_LOAD_FILAMENT`): calienta la boquilla, purga 100 mm y la limpia. Con una impresión en pausa usa la temperatura de impresión y después espera a 10 °C por debajo.
3. **Resume** (`PS_RESUME`): calienta a la temperatura de impresión, purga 5 mm en la bandeja, sale de la bandeja en línea recta y reanuda la impresión.

`Cancel print` (`PS_CANCEL`) cancela con `CANCEL_PRINT`.

> [!IMPORTANT]
> **La boquilla se queda en la bandeja de purga tras `PS_LOAD_FILAMENT`.** El `RESUME` de fábrica va a la posición de impresión en un solo movimiento recto de X, Y y Z, así que desde la bandeja cruzaría la brocha en diagonal y podría golpearla. Reanuda con el botón **Resume** de la ventana de cambio manual de filamento (`PS_RESUME`), el botón **Resume** de Print Status o `PS_RESUME_PRINT`; todos salen de la bandeja en línea recta antes. `PS_CANCEL` hace lo mismo antes de cancelar.
>
> **No reanudes con un `RESUME` simple (Fluidd o la consola) mientras la boquilla está en la bandeja de purga.** Usa `PS_RESUME_PRINT`. La primera vez que lo pruebes, ten una mano cerca del paro de emergencia.

## Pendientes

Los registros internos de cambios, pendientes e historial de versiones se conservan en documentación privada fuera del repositorio público.

## Apoyo al proyecto

Si este proyecto te resulta útil, puedes apoyar su desarrollo mediante [PayPal](https://paypal.me/borissdk).

## Créditos y agradecimientos

Este repositorio se mantiene como K1C CFS POWER SCREEN e incluye modificaciones específicas para la Creality K1C.

También se reconocen los proyectos y recursos utilizados por la base original:

- [GuppyScreen](https://github.com/ballaswag/guppyscreen) — interfaz táctil nativa para Klipper/Moonraker, creada por [ballaswag](https://github.com/ballaswag).
- [shadcn/ui](https://github.com/shadcn-ui/ui) — creada por [shadcn](https://github.com/shadcn) (MIT); gracias por sus lineamientos de UI, que permitieron construir PowerUI.
- [Lucide](https://lucide.dev/) — iconos de línea generales.
- [LVGL](https://github.com/lvgl/lvgl)
- [Z-Bolt Icons](https://github.com/Z-Bolt/OctoScreen)
- [k1-discovery](https://github.com/ballaswag/k1-discovery) — toolchain MIPS y helper `curl` compatible usados por el flujo de la K1C; agradecimiento a `ballaswag`.
- [Moonraker](https://github.com/Arksine/moonraker)
- [KlipperScreen](https://github.com/KlipperScreen/KlipperScreen)
- [Fluidd](https://github.com/fluidd-core/fluidd)
- [Klippain Shake&Tune](https://github.com/Frix-x/klippain-shaketune)

### Asistencia de IA

Parte de este proyecto se desarrolló con ayuda de Claude (Anthropic): aproximadamente el 30 % del trabajo de QA, las pruebas de rendimiento y simulaciones, y cerca del 60 % de la redacción de la documentación. Las decisiones de diseño, la revisión del código y las pruebas en la impresora las hizo el autor.

## Licencia y créditos

- **Código fuente:** GNU GPL-3.0 (ver [LICENSE](LICENSE)). PowerScreen es una modificación de [GuppyScreen](https://github.com/ballaswag/guppyscreen) de ballaswag.
- **[PowerUI](https://github.com/borferkic/PowerUI)** (sistema de diseño, guía visual, bocetos, iconos de línea y tema) fue estructurado, creado y estandarizado para impresión 3D por **Boris Fernández (Boris SdK)**. Está pensado para impresoras de la **serie K1 de Creality** con root, es de libre uso para las personas y **sin fines comerciales** (el uso por empresas con fines comerciales requiere el permiso del autor). Conserva el crédito si lo reutilizas (ver [NOTICE.md](NOTICE.md) y [LICENSE-POWERUI.md](LICENSE-POWERUI.md)).
- [PowerUI](https://github.com/borferkic/PowerUI) se basa en [shadcn/ui](https://github.com/shadcn-ui/ui) de [shadcn](https://github.com/shadcn) (MIT).
