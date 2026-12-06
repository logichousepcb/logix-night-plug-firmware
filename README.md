<h1 align="center">Logix Night Plug Firmware</h1>

<p align="center">
  Replacement firmware for the SWN04-US two-outlet smart plug with a night light (ESP8285, 1 MB).<br>
  Two switched outlets, a dimmable night light and one button, controlled from the plug, its own web page, an HTTP API or MQTT.<br>
  Installs over the Tasmota web OTA form.
</p>

## Features

- **Works on its own:** the button works at all times, including with no WiFi, no MQTT, and while the network code is busy, because it is scanned from a timer and not from the main loop. One press switches outlet 1, two presses outlet 2 and three presses the night light, as on Tasmota with three power devices. Holding the button for a second is reported as `hold` and switches nothing.
- **Night light:** dimmable 1-255 with gamma correction, smooth fades (0.5 s by default, adjustable per command) and two effects, `Pulse` and `Fast Pulse`. Stock Tasmota templates for this plug don't drive it at all.
- **Survives power cuts:** the outlet states are saved to flash the moment they change. The light's state (on/off, brightness, effect) is saved two seconds after the last change. Both are restored at power-up, before WiFi starts.
- **Names:** a device name (default `Logix Night Plug XXXX`) and a name per outlet (default `<name> 1` and `<name> 2`). The hostname follows the device name (e.g. `tree-plug.local`).
- **Settings page:** device and outlet names, admin password, WiFi (with scan), MQTT broker, firmware update.
- **Setup access point built in:** when there is no saved network, or the network is gone for a minute, an open AP `Logix-Night-Plug-XXXX` comes up at `192.168.4.1` with a captive portal. The saved network keeps being retried, and the AP goes away once it is back.
- **Comes back from Tasmota with its settings:** on the first boot it imports Tasmota's WiFi network, MQTT broker, both friendly names and both relay states (Tasmota 6.x/7.x and 8.x-14.x layouts, tested from 8.1.0.2 and 10.0.0). It then erases Tasmota's settings.
- **LogixDIY ready:** mDNS `_logix._tcp`, a public `GET /api/info` and retained MQTT discovery on `logix/discovery/<id>`, the same contract as the other Logix devices. The outlets and button have the Logix Outlet's shape. The night light has the RGB Plug's light API without the color.

See [API.md](API.md) for the HTTP and MQTT API and [DEVICE.md](DEVICE.md) for the hardware survey.

## Hardware

| GPIO | Function |
|---|---|
| 12 | Relay, outlet 1 (active high) |
| 14 | Relay, outlet 2 (active high) |
| 13 | Button (active low) |
| 5 | Night light (PWM, active high) |

There is no energy meter and no status LED. The pin map is hard-coded in [src/config.h](src/config.h). The button and night light pins aren't in any published template: they were found by probing (DEVICE.md §3).

## Building

[PlatformIO](https://platformio.org/):

```sh
pio run
```

This produces `.pio/build/logixnightplug/firmware.bin` (about 444 KB) and `firmware.bin.gz` (about 314 KB). The build fails if `firmware.bin.gz` is too big for the first install over a full Tasmota.

## Installing over Tasmota

Before you start, back up the Tasmota config: **Configuration → Backup Configuration** (or `http://<tasmota-ip>/dl`). The dump contains the WiFi and MQTT passwords: keep it private.

1. Open the Tasmota web page → **Firmware Upgrade** → **Upgrade by file upload**.
2. Choose `firmware.bin.gz` and click **Start upgrade**.
3. The device restarts into Logix Night Plug. On this first boot it imports the WiFi network, MQTT broker and names from Tasmota and rejoins the network. Look for it at the same IP address (if DHCP hands it out again) or at `<name>.local`, e.g. `tree-plug.local`.
4. If it can't join the network, connect to the WiFi network `Logix-Night-Plug-XXXX` and set it up at `http://192.168.4.1`.

From the command line:

```sh
curl -s http://<tasmota-ip>/up > /dev/null
curl -F "u2=@.pio/build/logixnightplug/firmware.bin.gz" http://<tasmota-ip>/u2
```

### Tasmota older than 8.2

Tasmota before 8.2 (ESP8266 core 2.6.1) can't take gzip images and rejects non-Tasmota images as "Not compatible". On those:

1. Check **Free Program Space** on the Information page: it must be more than about 440 KB, the size of the plain `firmware.bin`. If it isn't, install `tasmota-minimal.bin` first.
2. Turn off the compatibility check: console `SetOption78 1`, or `http://<tasmota-ip>/cm?cmnd=SetOption78%201`.
3. Upload the plain `firmware.bin` (not the `.gz`):

```sh
curl "http://<tasmota-ip>/cm?cmnd=SetOption78%201"
curl -s http://<tasmota-ip>/up > /dev/null
curl -F "u2=@.pio/build/logixnightplug/firmware.bin" http://<tasmota-ip>/u2
```

After that the plug runs this firmware's own bootloader, which unpacks gzip, so later updates can use either file.

The outlets keep the on/off state Tasmota last saved. The night light starts off at full brightness. From then on everything keeps its state through power cuts and updates.

## Updating

Settings → **Firmware** accepts `firmware.bin` or `firmware.bin.gz`. Or:

```sh
curl -F "firmware=@.pio/build/logixnightplug/firmware.bin.gz" http://<device>/update
```

### Going back to Tasmota

The full Tasmota image is larger than the free update space. Upload `tasmota-minimal.bin.gz` first, then the full Tasmota from its own upgrade page. Then apply this template, which adds the button and the night light:

```json
{"NAME":"SWN04-US","GPIO":[0,0,0,0,0,416,0,0,224,32,225,0,0,0],"FLAG":0,"BASE":18}
```

## License

[MIT](LICENSE)
