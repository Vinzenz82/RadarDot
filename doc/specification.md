# Project Specification: ESP32-C3 Presence Sensor

**Version:** 1.0  
**Date:** 2026-03-22  
**Status:** Draft

---

## 1. Overview

This project implements a battery- or mains-powered presence sensor based on the XIAO ESP32-C3 module. The LD2410C sensor detects occupancy via its digital output pin. On every state change, an MQTT message is published; the system then enters Deep Sleep.

---

## 2. Hardware

| Component | Part | Notes |
|---|---|---|
| Microcontroller | Seeed XIAO ESP32-C3 | ESP32-C3, 4 MB Flash, Wi-Fi, BLE |
| Presence Sensor | HiLink LD2410C | Digital output (OUT pin) only |

### 2.1 Pin Assignment

| ESP32-C3 GPIO | Function | Direction |
|---|---|---|
| GPIO 2 | LD2410C OUT | Input, interrupt-capable, ext1 wake-up source |
| 3V3 | LD2410C VCC | Power |
| GND | LD2410C GND | Power |

### 2.2 LD2410C – Digital Output Usage

- The **OUT pin** of the LD2410C is **HIGH** when presence is detected, **LOW** when the area is clear.
- The sensor's UART serial interface is **not** used.
- Sensor configuration (sensitivity, hold time) is done separately via the HiLink app over BLE.

---

## 3. Software

### 3.1 Framework & Toolchain

| Component | Version |
|---|---|
| Framework | ESP-IDF |
| Target SDK | ESP-IDF ≥ 5.2 |
| Language | C |
| Build System | CMake (idf.py) |

### 3.2 Functional Overview

```
┌─────────────────────────────────────────────┐
│                  Boot Sequence              │
│  1. Initialize NVS                          │
│  2. Check stored Wi-Fi credentials          │
│  3a. Found → connect to Wi-Fi               │
│  3b. Not found → start BLE Provisioning     │
│  4. Start MQTT client                       │
│  5. Read LD2410C GPIO state                 │
│  6. Publish MQTT message                    │
│  7. Wait for publish acknowledgement        │
│  8. Enter Deep Sleep (wake-up: GPIO edge)   │
└─────────────────────────────────────────────┘
```

---

## 4. Wi-Fi Provisioning

- Method: **BLE Provisioning** via `wifi_provisioning` component (ESP-IDF)
- Protocol: `PROV_TRANSPORT_BLE`
- Provisioning App: **ESP BLE Provisioning** (Android/iOS)
- Service name: configurable via `menuconfig` (default: `PROV_PRES_SENSOR`)
- Flow:
  1. On first boot (no credentials stored in NVS), BLE provisioning mode starts.
  2. The user connects via the app and supplies SSID and password.
  3. Credentials are saved to NVS.
  4. BLE is disabled and the Wi-Fi connection is established.
  5. On all subsequent boots, the provisioning step is skipped.
- **Reset:** Provisioning reset (NVS erase) via long press of GPIO 9 (BOOT button) > 5 s during boot.

---

## 5. MQTT

### 5.1 Configuration via `menuconfig`

All MQTT parameters are configured through `Kconfig`:

```kconfig
menu "MQTT Configuration"

    config MQTT_BROKER_URL
        string "Broker URL"
        default "mqtt://192.168.1.100"
        help
            MQTT broker URL. Format: mqtt://<host> or mqtts://<host>

    config MQTT_PORT
        int "Broker Port"
        default 1883
        help
            MQTT broker port (default: 1883, TLS: 8883)

    config MQTT_USERNAME
        string "Username"
        default ""
        help
            MQTT username (leave empty for no authentication)

    config MQTT_PASSWORD
        string "Password"
        default ""
        help
            MQTT password

    config MQTT_CLIENT_ID
        string "Client ID"
        default "esp32c3_presence"
        help
            Unique MQTT client ID

    config MQTT_USE_SSL
        bool "Enable TLS/SSL"
        default n
        help
            Use encrypted MQTT connection (mqtts://)

    config MQTT_TOPIC
        string "MQTT Topic"
        default "presence/room"
        help
            Topic for presence messages

endmenu
```

### 5.2 Message Format

An MQTT message is published on **every state change** of the LD2410C output (rising and falling edge).

**Topic:**
```
presence/room
```

**Payload (plain integer):**
```
1
```
or
```
0
```

| Value | Description |
|---|---|
| `1` | Presence detected |
| `0` | Area clear |

**QoS:** 1 (At least once)  
**Retain:** `true` – so that new subscribers receive the last known state immediately

### 5.3 MQTT Client Settings

The following settings are applied directly in code when initialising the `esp_mqtt_client_config_t` struct:

```c
mqtt_cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
mqtt_cfg.network.timeout_ms = 30000;
```

| Setting | Value | Notes |
|---|---|---|
| `crt_bundle_attach` | `esp_crt_bundle_attach` | Uses ESP-IDF built-in CA bundle for TLS verification |
| `network.timeout_ms` | `30000` | Network operation timeout: 30 s |

> **Note:** `crt_bundle_attach` is required when `CONFIG_MQTT_USE_SSL` is enabled. It is harmless when TLS is disabled but should be conditionally compiled (`#if CONFIG_MQTT_USE_SSL`) to avoid pulling in the certificate bundle unnecessarily.

### 5.4 Publish Acknowledgement

- After publishing, the system waits for the **PUBACK** acknowledgement from the broker (QoS 1).
- The system only enters Deep Sleep after a successful PUBACK.
- Timeout: 10 seconds. On timeout, the error is logged and the system enters Deep Sleep regardless.

---

## 6. Deep Sleep

- The system enters **Deep Sleep** after a successful MQTT publish.
- **Wake-up source:** GPIO interrupt on the LD2410C OUT pin
  - Rising edge → presence detected → wake up
  - Falling edge → presence gone → wake up
- After waking, the system runs the full boot sequence (without re-provisioning, as credentials remain in NVS).
- The wake-up reason is evaluated via `esp_sleep_get_wakeup_cause()`.

---

## 7. Error Handling

| Scenario | Behaviour |
|---|---|
| Wi-Fi connection fails | 3 retries, then Deep Sleep for 60 s, retry on next boot |
| MQTT connection fails | 3 retries, then Deep Sleep for 60 s |
| PUBACK timeout | Log error, enter Deep Sleep regardless |
| Provisioning timeout | After 5 min of BLE provisioning → Deep Sleep; next boot restarts provisioning |

---

## 8. Logging

- Log level configurable via `menuconfig` (`CONFIG_LOG_DEFAULT_LEVEL`)
- Recommended for production: `WARN`
- Recommended for development: `DEBUG`

Relevant log tags:

| Tag | Description |
|---|---|
| `PRES_MAIN` | Main flow, boot, sleep |
| `PRES_WIFI` | Wi-Fi / provisioning |
| `PRES_MQTT` | MQTT connection, publish |
| `PRES_SENSOR` | LD2410C GPIO state |

---

## 9. Project Structure

```
presence_sensor/
├── CMakeLists.txt
├── sdkconfig.defaults
├── Kconfig.projbuild          # MQTT menuconfig
├── main/
│   ├── CMakeLists.txt
│   ├── main.c                 # Entry point, sleep logic
│   ├── wifi_prov.c / .h       # BLE provisioning
│   ├── mqtt_client.c / .h     # MQTT connection & publish
│   └── sensor.c / .h         # LD2410C GPIO handling
└── README.md
```

---

## 10. Open Points / TODOs

- [ ] Evaluate debouncing of the LD2410C OUT signal (configure hold time on sensor)
- [ ] Define TLS certificate handling for `mqtts://` (embed CA certificate?)
- [ ] Measure and document Deep Sleep current consumption
- [ ] Define watchdog timeout
- [ ] OTA update strategy (out of scope for v1.0)
