# SWN04-US Two-Outlet Night-Light Plug — Tree Plug

Device survey taken **2026-12-06** from the running Tasmota firmware at `192.168.22.69`,
using the Tasmota HTTP command API (`/cm?cmnd=...`) and the config dump (`/dl`). The pin map
was then probed on the device (§3), with the template restored afterwards.

## 1. Summary

| Item | Value |
|---|---|
| Product | SWN04-US plug-in smart plug: **2 switched outlets**, a **dimmable night light** and **1 button**. No energy monitoring, no status LEDs |
| Location | Christmas tree (`Tree_Plug_1`, `Tree_Plug_2`) |
| MCU | **ESP8285** (ESP8266 core with 1 MB flash built in), running at 80 MHz |
| Flash | **1 MB** (chip ID `0x144051`), flash mode DOUT (3), 40 MHz |
| Energy meter IC | None |
| Outlets / relays | 2 relays: Relay1 = GPIO12 (`POWER1`), Relay2 = GPIO14 (`POWER2`) |
| Night light | GPIO5, active high, PWM-dimmable. **Not in the Tasmota template**: found by probing |
| Buttons | 1 button, GPIO13, active low. **Not in the Tasmota template**: found by probing |
| LEDs | None |
| Firmware at survey | Tasmota **10.0.0 (lite)** (build 2021-10-19), core 2.7.4.9, SDK 2.2.2-dev |

No public Tasmota template exists for the SWN04-US. The closest is the SWN03 (one outlet, night
light on PWM), which has a different pin map.

## 2. Network identity

| Item | Value |
|---|---|
| IP address | 192.168.22.69 / 255.255.255.0, via DHCP, `WifiConfig 2` |
| Gateway / DNS | 192.168.22.1 / 192.168.22.1 |
| MAC | `84:0D:8E:4B:2D:12` |
| Hostname | `2-plug-3346` (Tasmota); `tree-plug` under Logix Night Plug |
| Wi-Fi SSID | `ESP`, channel 11, 802.11n, −71 dBm |
| Web server | Admin mode, no web password |

## 3. GPIO map

The template on the device covered the relays only:

```json
{"NAME":"Bolun","GPIO":[0,0,0,0,0,0,0,0,224,0,225,0,0,1],"FLAG":0,"BASE":18}
```

The ESP8266 template array is in the order GPIO0, 1, 2, 3, 4, 5, 9, 10, 12, 13, 14, 15, 16, A0.
Under it, Tasmota had no button and no control of the night light.

**Probe, 2026-12-06.** The free pins were configured as Tasmota switches (`SetOption114 1`, so
they switch nothing) and their idle levels read. Then they were driven high as test relays while
someone watched the plug. Afterwards the original template and `SetOption114 0` were restored.

| GPIO | Idle level (input, pull-up) | Result |
|---|---|---|
| 0 | high | nothing seen when driven high |
| 1 | high | not driven (UART TX) |
| 2 | high | nothing seen when driven high |
| 3 | high | not driven (UART RX) |
| 4 | high | nothing seen when driven high |
| **5** | **low** | **night light**: lights when driven high, dims smoothly as Tasmota PWM (8 % visibly dimmer than 100 %) |
| 9, 10 | high | not driven |
| **12** | — | **Relay 1** (outlet 1), from the template |
| **13** | high | **button**: went low on both of two presses (2 s holds) |
| **14** | — | **Relay 2** (outlet 2), from the template |
| 15 | low (boot strap pull-down) | nothing seen when driven high |
| 16 | low | nothing seen when driven high |

Which physical outlet is relay 1 has not been checked (§10).

As a Tasmota template:

```json
{"NAME":"SWN04-US","GPIO":[0,0,0,0,0,416,0,0,224,32,225,0,0,0],"FLAG":0,"BASE":18}
```

## 4. Button

| Presses | Tasmota (3 power devices) | Logix Night Plug |
|---|---|---|
| 1 | `POWER1` | toggles outlet 1 |
| 2 | `POWER2` | toggles outlet 2 |
| 3 | `POWER3` | toggles the night light |
| hold 1 s | — | reported as `hold`, switches nothing |

Under Tasmota the button did nothing, because the template didn't list it.

## 5. Behaviour and configuration (Tasmota)

| Setting | Value | Meaning |
|---|---|---|
| PowerOnState | 3 | Restore the last saved relay state after a power cycle |
| SaveState / SaveData | 1 / 1 | — |
| LedState | 1 | No LED pins, so no effect |
| Rules 1/2/3 | Empty, all OFF | — |
| Timers | All 16 disabled | — |
| Friendly names | `Tree_Plug_1`, `Tree_Plug_2` | Device name `Tree_Plug_1`, topic `2-plug` |
| State at survey | Both relays OFF | — |
| Boot count / saves | 21 boots / 246 saves | Since 2021-11-13 |
| Free memory | Heap ≈ 25–28 KB; program 500 KB, **free program space 500 KB** | `lite` build |
| Time | Tasmota defaults (`+01:00`, EU DST) | — |

## 6. MQTT

| Item | Value |
|---|---|
| Broker | `192.168.1.130:1883`, user `esp` |
| Client ID | `DVES_4B2D12` |
| Topic | `2-plug`, group topic `tasmotas`, FullTopic `%prefix%/%topic%/` |
| Retain flags | All off |

## 7. Flash and OTA

- **1 MB**, same layout as the other Logix plugs: the firmware uses `eagle.flash.1m64.ld`
  (LittleFS 64 KB at `0xEB000`–`0xFB000`).
- Tasmota 10.0.0 *lite* reports **500 KB** free, so even the plain `.bin` (≈ 444 KB) would
  fit. The README still says `firmware.bin.gz` (≈ 314 KB), which works on every Tasmota
  8.2+ build.
- GPIO5 has no boot strap role, so the night light can be driven from power-up.
- Under Logix Night Plug, 504 KB is free for updates, so plain `firmware.bin` uploads work.

## 8. Backups

`backup/` holds the `Status 0` JSON and the `/dl` config dump from before the install. **The
dump contains the WiFi and MQTT passwords**: it is git-ignored and must not be published.

## 9. Tasmota settings sector (for the first-boot import)

- Tasmota **10.0.0**, `SaveAddress` was `F7000` at the survey and moved on with every save
  during the probe (`F5000`, then `F4000` just before the install); `CfgHolder 4617`, `CR 399/699`.
- The dump decoded (passwords never printed) to the same layout as 11.1.0 and 12.0.2:
  `cfg_size` 4096, version `0x0A000000`, `save_flag` 265, power `0x00000000` at `0x2E8`,
  MQTT port 1883 at `0xEFC`, text pool at `0x017`: 0 OTA URL, 4 SSID `ESP`, 6 password,
  12 MQTT host `192.168.1.130`, 14 MQTT user `esp`, 15 MQTT password, 17 topic `2-plug`,
  **44 friendly name 1 `Tree_Plug_1`, 45 friendly name 2 `Tree_Plug_2`**.
- The firmware imports WiFi, MQTT, both relay states (bits 0 and 1 of `0x2E8`) and both
  friendly names as the outlet names. The device name is what the two have in common, with
  trailing separators dropped: `Tree_Plug`.

## 10. Install log and open items

- **Installed Logix Night Plug 1.0.0 on 2026-12-06** over Tasmota's upload form
  (`firmware.bin.gz`, SHA-256 `2316d5a1…05fc616`). The first boot imported the Tasmota 10.0.0
  settings from **`0xFB000`** (Tasmota writes a fresh copy there on the restart after an
  upload): WiFi `ESP`, MQTT `192.168.1.130:1883`, the name `Tree_Plug` and the outlet names
  `Tree_Plug_1` / `Tree_Plug_2`, both outlets off. It rejoined at 192.168.22.69 as
  `tree-plug` and connected to MQTT.
- **Button confirmed** on site: 6 presses gave single (outlet 1 on), double (outlet 2 on) and
  triple (night light on), with no miscounts.
- **Self-update confirmed:** the plain `firmware.bin` was uploaded to `/update`. Both outlets
  (on) and the light (on, brightness 60) came back after the restart.
- **Second plug, `Dual Nightlight 1` (192.168.22.6, MAC `84:0D:8E:4B:26:F2`), 2026-12-06.**
  It ran Tasmota **8.1.0.2** (core 2.6.1, built 2019-12-30) as module *Sonoff Basic* (one
  power device), with 548 KB free. No backup was kept, at the owner's request. Its settings
  were decoded in memory only, to check the layout: the same text pool as 10.0.0 (SSID at
  index 4, MQTT port at `0xEFC`, friendly names at 44/45, version `0x08010002`). Firmware
  1.0.1 accepts 8.x, which 1.0.0 didn't.
  Core 2.6.1 takes no gzip, and Tasmota 8.1 refuses foreign images unless the compatibility
  check is off, so the install was `SetOption78 1`, then the plain `firmware.bin` (SHA-256
  `b135dda1…338947f6`) to `/u2`. The first boot imported the 8.1.0 settings from `0xF4000`:
  WiFi `ESP`, the name `Dual Nightlight 1` (hostname `dual-nightlight-1`), outlet 1 on, outlet 2
  off. Outlet 2 and the light (PWM 80/1023 at brightness 80) were exercised over the API.
  Its MQTT broker `192.168.1.115` doesn't answer (it didn't under Tasmota either).
- **Open:** which physical outlet is outlet 1 (GPIO12). Plug a lamp into one outlet and press
  the button once to find out. If it matters, rename the outlets on the Settings page.
