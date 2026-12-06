# Logix Night Plug HTTP and MQTT API

All endpoints are on port 80 of the device (e.g. `http://192.168.22.69` or `http://<hostname>.local`).

- **Requests:** `POST` parameters are sent form-encoded (`application/x-www-form-urlencoded`) or as a query string.
- **Responses:** JSON.
- **Authentication:** none by default. Once an admin password is set, every endpoint except `GET /api/info` requires HTTP Basic auth with user `admin` (for curl: `-u admin:<password>`).

Actions return `{"ok":true,"message":"..."}` with HTTP 200. Errors return `{"ok":false,"message":"..."}` with HTTP 400. Actions that restart the device also return `"restart":true`.

**The outlets:** two, numbered 1 and 2, with keys `outlet1` and `outlet2`. Anywhere an outlet is given, `1`, `2`, `outlet1`, `outlet2` or `all` is accepted. Each outlet has its own name (default `<device name> 1` / `2`).

**The night light** is a separate dimmable light: brightness and effects, no color.

**The button** (button 1): a single press toggles outlet 1, a double press outlet 2 and a triple press the night light. Presses less than 0.4 s apart count together; a triple press acts at the third press. Holding the button for 1 s is a `hold`, which is reported and switches nothing.

# Identifying the device

The device follows the same Logix contract as the other Logix devices, so the LogixDIY integration can discover it.

## mDNS / zeroconf

The device advertises `_logix._tcp.local.` (and `_http._tcp`) on port 80, with these TXT records:

| Key | Example | Meaning |
|---|---|---|
| `model` | `logixnightplug` | machine-readable model; stays the same across firmware versions |
| `id` | `840d8e4b2d12` | lowercase MAC without separators; stable unique ID |
| `fw` | `1.0.0` | firmware version |
| `api` | `1` | API contract version; increases only on breaking changes |
| `name` | `Tree_Plug` | device name |
| `manufacturer` | `Logix` | |

## GET /api/info

Never requires a password.

```json
{
  "manufacturer": "Logix", "model": "logixnightplug", "name": "Tree_Plug",
  "id": "840d8e4b2d12", "mac": "84:0D:8E:4B:2D:12", "hostname": "tree-plug", "ip": "192.168.22.69",
  "fw": "1.0.0", "api": 1, "authRequired": false,
  "capabilities": {
    "outlets": 2, "buttons": 1,
    "outletKeys": ["outlet1", "outlet2"],
    "outletNames": ["Tree_Plug_1", "Tree_Plug_2"],
    "actions": ["single", "double", "triple", "hold"],
    "statusLight": {"type": "dimmer", "effects": ["None", "Pulse", "Fast Pulse"]},
    "energy": false, "energyMeters": 0
  },
  "mqtt": {"enabled": true, "connected": true, "topic": "logixnightplug/840d8e4b2d12"}
}
```

`statusLight.type` is `dimmer`: brightness only. The Logix RGB Plug reports `rgb`.

## MQTT discovery

When MQTT is enabled, the same JSON is published, retained, to `logix/discovery/<id>`.

# The outlets

## Read everything

`GET /api/controller`

```json
{
  "uptimeMs": 81234,
  "name": "Tree_Plug",
  "outlets": [
    {"outlet": 1, "key": "outlet1", "name": "Tree_Plug_1", "state": "on"},
    {"outlet": 2, "key": "outlet2", "name": "Tree_Plug_2", "state": "off"}
  ],
  "buttons": [
    {"button": 1, "key": "button", "pressed": false, "pressCount": 6, "lastAction": "triple", "actionCount": 3, "lastActionMsAgo": 5120}
  ],
  "light": {"state": "on", "brightness": 60, "effect": "None"}
}
```

- `buttons[0].pressCount`: physical presses since boot (a triple press counts 3).
- `buttons[0].actionCount`: physical and simulated actions since boot (a triple press counts 1). When polling, a change means a new action; `lastAction` says which (`single`, `double`, `triple`, `hold`, or `none` before the first).

## Switch an outlet

`POST /api/outlet`

| Parameter | Value |
|---|---|
| `outlet` | `1`, `2`, `outlet1`, `outlet2` or `all` (default: outlet 1) |
| `state` | `on`, `off` or `toggle` (default `toggle`) |

```sh
curl -X POST -d "outlet=2&state=on" http://192.168.22.69/api/outlet
# {"ok":true,"message":"Outlet 2 on."}
curl -X POST -d "outlet=all&state=off" http://192.168.22.69/api/outlet
# {"ok":true,"message":"Outlet 1 off, outlet 2 off."}
```

The new state is saved to flash immediately and restored after a power cut.

## Simulate a button press

`POST /api/controller/press` with `button=1` and `action=single|double|triple|hold` (default `single`; `presses` is accepted as another name for `action`, as on the other Logix devices). This behaves exactly like the physical button, and counts as an action.

# The night light

## Read

`GET /api/light`

```json
{"state": "on", "brightness": 60, "effect": "None", "effects": ["None", "Pulse", "Fast Pulse"]}
```

## Change

`POST /api/light`

| Parameter | Value |
|---|---|
| `state` | `on`, `off` or `toggle` |
| `brightness` | 1-255 (`0` turns the light off) |
| `effect` | `None`, `Pulse` or `Fast Pulse` |
| `transition` | fade time in seconds, 0-60 (default 0.5) |

Give any combination. Giving a brightness or effect without `state` also turns the light on.

```sh
curl -X POST -d "brightness=40" http://192.168.22.69/api/light
# {"ok":true,"message":"Light on."}
curl -X POST -d "state=off&transition=3" http://192.168.22.69/api/light
```

The light state is saved to flash 2 s after the last change and restored after a power cut.

# Device

| Endpoint | Purpose |
|---|---|
| `GET /api/info` | identity and capabilities (no password required) |
| `GET /api/status` | firmware, network, uptime, heap, raw button state, light summary with the PWM duty |
| `POST /api/device` | `name` (1-32 chars; restarts if the hostname changes), `outlet1Name` / `outlet2Name` (blank = default), `admin` (4-64 chars), `adminClear=1` |
| `GET /api/scan` | WiFi scan; returns `{"scanning":true}` until the results are ready; `?fresh=1` starts a new scan |
| `POST /api/wifi` | `ssid`, `pass` (blank for an open network); saves and restarts |
| `POST /api/forget` | erase the saved network and restart into the setup AP |
| `GET /api/mqtt` | MQTT settings and connection status (the password is never returned) |
| `POST /api/mqtt` | `host` (blank turns MQTT off), `port`, `user`, `pass` (blank keeps the saved one), `passClear=1`, `topic` (blank = default) |
| `GET /api/log` | recent log lines (plain text) |
| `POST /api/reboot` | restart |
| `POST /update` | firmware upload, multipart field `firmware`; `.bin` or `.bin.gz` |

# MQTT

Set the broker on the Settings page. The device connects with its hostname as the client ID and retries every 10 s. Every topic sits under the base topic `T`. The default is `logixnightplug/<id>`. All messages are QoS 0.

## Published by the device

| Topic | Retained | Payload |
|---|---|---|
| `T/status` | yes | `online`, or `offline` (last will) |
| `T/state` | yes | same JSON as `GET /api/controller`, without `uptimeMs` and `lastActionMsAgo`. Sent on every change and at least every 60 s |
| `T/button/1/action` | no | `single`, `double`, `triple` or `hold`: one message per button action, physical or simulated |
| `T/result` | no | reply to each command: `{"command":"outlet","ok":true,"message":"Outlet 1 on."}` |

## Commands

| Topic | Payload | HTTP equivalent |
|---|---|---|
| `T/outlet/N/set` | `ON`, `OFF` or `TOGGLE` (N = `1`, `2`, `outlet1`, `outlet2`, `all`) | `POST /api/outlet` |
| `T/set` | JSON: `{"outlet1":"on"}`, `{"2":false}` or `{"all":"toggle"}` | `POST /api/outlet` |
| `T/light/set` | `ON`, `OFF`, `TOGGLE`, or JSON: `{"state":"on","brightness":128,"effect":"Pulse","transition":1}` | `POST /api/light` |
| `T/press` | `1` or `single` / `double` / `triple` / `hold`, or `{"button":1,"action":"double"}` | `POST /api/controller/press` |
| `T/get` | anything | republishes `T/state` |

```sh
mosquitto_pub -h <broker> -t logixnightplug/840d8e4b2d12/outlet/2/set -m ON
mosquitto_pub -h <broker> -t logixnightplug/840d8e4b2d12/light/set -m '{"brightness":30,"effect":"Pulse"}'
mosquitto_sub -h <broker> -t 'logixnightplug/840d8e4b2d12/#' -v
```
