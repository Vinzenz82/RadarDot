#pragma once
#include "esp_err.h"

/**
 * @brief Initialize Wi-Fi stack (netif, event loop, wifi driver).
 *
 * Must be called once before wifi_prov_connect_or_provision().
 * Registers internal event handlers for WIFI_EVENT, IP_EVENT, and WIFI_PROV_EVENT.
 */
void wifi_prov_init_stack(void);

/**
 * @brief Connect to Wi-Fi using stored credentials, or start BLE provisioning.
 *
 * - If credentials exist in NVS: connects to Wi-Fi, retries up to 3 times,
 *   then enters deep sleep for 60 s on persistent failure (does not return).
 * - If no credentials: starts BLE provisioning (service name from Kconfig),
 *   waits up to 5 minutes. On timeout: enters deep sleep (does not return).
 *
 * Blocks until an IP address is obtained.
 *
 * @return ESP_OK when Wi-Fi is connected and IP address is available.
 */
esp_err_t wifi_prov_connect_or_provision(void);
