# EleksTubeIPS, fork for the IPSTube H401

This is a fork of [judge2005/EleksTubeIPS](https://github.com/judge2005/EleksTubeIPS) for the IPSTube H401
(one button, colour LEDs, hardware dimming), on top of release **v2.2.1**. Upstream's README follows below
this section; this one only lists what is different.

This `main` branch is upstream's `main` plus this README. Each change is on its own branch, on top of
v2.2.1, with a link to its diff against upstream, and is meant to be easy to offer upstream. All of them
together are on [`trial/all-features`](https://github.com/Toon-nooT/EleksTubeIPS/tree/trial/all-features), the branch to build for testing
everything at once.

**Upstream behaviour stays the default**: every new setting starts off, so the clock behaves like v2.2.1
until you change something. Always on: the Files page previews and Color buttons, the face cache, the
24-bit fix and the diagnostics.

**Status: checked in a simulator of the web UI and the displays; not yet run on a clock.**

## What's different

| What | Upstream v2.2.1 | This fork | Where | Branch |
|---|---|---|---|---|
| Files page | a list of names | a **preview** of each face, icon pack and slide show | Files page | [`feature/face-thumbnails`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/face-thumbnails) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/face-thumbnails)) |
| Face colours | as uploaded | **Color** button per face: hue + strength, live preview, Save & Use | Files page | [`feature/face-color`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/face-color) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/face-color)) |
| Changing faces | unpacks every time (a few seconds) | **going back to the previous face is instant** (two cache directories); a failed unpack leaves the shown face whole | automatic | [`feature/face-cache`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/face-cache) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/face-cache)) |
| Face rotation | none | **Rotate Clock Faces**: off / 15 min / 1 h / 6 h / 24 h | Clock page | [`feature/face-cycle`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/face-cycle) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/face-cycle)) |
| Changing a picture on all displays | snaps | **Fade**: off / quick / slow, through black (backlight) | Clock page (hardware-dimming builds) | [`feature/image-fade`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/image-fade) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/image-fade)) |
| Screen saver | Blank, Matrix | + **Snow**, different on each display, settling into drifts | Screen Saver page | [`feature/snow`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/snow) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/snow)) |
| The one button | click: next display mode; hold: on/off | **Button Click**: display / face / brightness / screen saver; **Button Hold**: one of those when held 1.5 s (on/off stays at 0.5-1.5 s) | Clock page | [`feature/button-actions`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/button-actions) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/button-actions)) |
| 24-bit BMP faces | garbled colours (bug) | drawn right | automatic | [`fix/24bpp-colours`](https://github.com/Toon-nooT/EleksTubeIPS/tree/fix/24bpp-colours) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...fix/24bpp-colours)) |
| Diagnostics | none | stalls, restarts and crashes kept across reboots, shown on the Info page; core dump download (`/diag/coredump.bin`) | Info page | [`feature/diagnostics`](https://github.com/Toon-nooT/EleksTubeIPS/tree/feature/diagnostics) ([diff](https://github.com/Toon-nooT/EleksTubeIPS/compare/v2.2.1...feature/diagnostics)) |
| Build | | `patches/*.patch` kept in LF, so the library patches apply on Windows checkouts | | [`ipstube-h401`](https://github.com/Toon-nooT/EleksTubeIPS/tree/ipstube-h401) |

**Settings:** the new ones (groups `button`, `face_rotation`, `fade`) come after upstream's, so moving from
the release to `trial/all-features` keeps your settings. A build with a different set or order of these
groups starts with default settings (Wi-Fi is kept), so stay on one line: release -> trial -> later
trials. Face colours are kept in `/ips/face_colors.json`, not in the settings.

**Size:** `ipstube_dim` from `trial/all-features` is 1,233,888 B, +42 KB over v2.2.1 built the same way.

## Pictures

From the simulator, which draws the displays the way the firmware does.

**Recolour a face** on the Files page. The face is a generated test face (16-bit with alpha: a rainbow
ring with soft edges and grey digits) at hue 90, strength 50: the ring turns, the grey digits take on the
colour, the soft edges stay soft. The preview uses the same integer math as the firmware, compared over
every RGB565 colour.

<img src="docs/fork/11-face-color.png" width="420" alt="The Color popup: a six-digit preview, hue and strength sliders, Save &amp; Use and Reset">

**Snow** screen saver, after a minute.

<img src="docs/fork/08-snow.png" width="700" alt="Snow falling on the six displays, with drifts at the bottom">

**Rotate Clock Faces** and **Fade** on the Clock page.

<img src="docs/fork/06-face-cycle.png" width="420" alt="Clock page: Rotate Clock Faces off / 15 min / 1 h / 6 h / 24 h"> <img src="docs/fork/09-image-fade.png" width="420" alt="Clock page: Fade off / quick / slow">

## Not visible, but different

- **Face cache:** each cache (faces, weather icons, slides) has a second directory. A set is unpacked
  into the one not in use and only switched to once complete, so a power cut or a full filesystem during
  an unpack can't leave half a face on the displays.
- **Diagnostics:** heartbeats from the clock, Wi-Fi and LED tasks; a stall is logged with where the task
  was stuck. No passwords or keys are logged. Built only with `-D DIAGNOSTICS` (set for `ipstube` and
  `ipstube_dim`).

## Following upstream

The fork follows upstream releases: on a new one, the branches are rebased onto it, and the old ones are
kept as `backup/...` branches.

---

# A Custom Firmware for the EleksTube IPS V1 clock and its clones

## Installation

To install or update to the latest version, I recommend you use the [installation page](https://judge2005.github.io/EleksTubeIPS/) - it requires either Chrome or Edge on a desktop. The page provides a link to a backup page that can be used to backup your old firmware and restore it if you want to go back to it. After you have installed it you should be given the option to connect it to WiFi, if not there is a "Configure WiFi" option on that page too.

For other ways to install it see [the wiki](https://github.com/judge2005/EleksTubeIPS/wiki/Installation).

There are also other ways to [configure the WiFi connection](https://github.com/judge2005/EleksTubeIPS/wiki/Connecting-to-WiFi).

## Features of This Firmware

This firmware uses the WiFi support that your clock already has to sync the time with the internet and to provide an easy way to configure the clock and change the display:

* It can display the time, the date or a weather forecast.
* It synchronizes the time with NTP so it is very accurate.
* It automatically handles timezone and DST conversions.
* All clock configurarion is done using a web interface.
  * Set the timezone information
  * Set the hours the clock is on
  * Switch between a six digit clock showing seconds and a four digit AM/PM display
  * Enable/disable leading zeros
  * Switch the display between time, date and the weather
  * Set the date format
  * Set the backlight effects and colors
  * Upload, delete and select the images used for the clock display
  * Configure the weather forecast
  * Upload, delete and select the icons used for the weather display
  * Upload, delete and select images for slide show mode
* Clock faces and weather icons can be selected using the buttons.
* You can switch between time, date, weather and slide show using the buttons.
* You can automatically cycle through display modes.
* It has a screen saver.
* There is also a tool to convert images in to a format that can be displayed on the clock
* It can connect to a MQTT broker, primarily to allow use of movement and luminance sensors, setting a custom display value and controlling all aspects of the clock - including uploading image packs. See the [User Guide](https://github.com/judge2005/EleksTubeIPS/wiki/User-Guide#mqtthome-assistant) for details.
* You can also set custom display values using curl
* There are specific variants for these clocks:
  * EleksTube v1
  * Elekstube v2
  * Si Hai
  * NovelLife SE
  * PCBWay 'Punkcyber'
  * IPSTube, with and without underlighting and with and without hardware dimming
  * IPSTube gen3
  * Marveltubes

This image shows the clock running in 4 digit mode with weather forecast

![Captive Portal](docs/original.jpg)

This shows a weather forecast using colored icons:

![Captive Portal](docs/weather_display.jpg)

This shows the digital rain screen saver:

![Captive Portal](docs/matrix.jpg)

## Documentation

See [the wiki](https://github.com/judge2005/EleksTubeIPS/wiki "wiki") for detailed information on how to build, install and use this firmware.

* [User Guide](https://github.com/judge2005/EleksTubeIPS/wiki/User-Guide) shows you how to configure and control your clock.
* [Image Collections](https://github.com/judge2005/EleksTubeIPS/wiki/Image-Collections) tells you how to prepare new clock faces and weather icon sets so that they can be uploaded to the clock and used.
* [Hardware Modification](https://github.com/judge2005/EleksTubeIPS/wiki/Hardware-Modification) details a mod that you might want to make to your clock, but only if you are comfortable wielding a soldering iron.

## Credits

[Original documentation and software from EleksMaker.](https://wiki.eleksmaker.com/doku.php?id=ips)

This code wouldn't exist without the work done by the people on [this reddit discussion](https://www.reddit.com/r/arduino/comments/mq5td9/hacking_the_elekstube_ips_clock_anyone_tried_it/).
