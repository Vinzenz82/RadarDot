#pragma once
#include "esp_err.h"

/**
 * @brief Initialize and connect the MQTT client.
 *
 * Configures the client from Kconfig values, starts it, and blocks
 * until MQTT_EVENT_CONNECTED is received or retries are exhausted.
 *
 * On 3 consecutive failures, enters deep sleep for 60 s (does not return).
 *
 * @return ESP_OK on successful connection.
 */
esp_err_t mqtt_app_start(void);

/**
 * @brief Publish a presence message and wait for PUBACK.
 *
 * Publishes payload "1" or "0" to CONFIG_MQTT_TOPIC with QoS 1,
 * retain=true. Waits up to 10 seconds for PUBACK.
 * On timeout, logs an error and returns ESP_OK so the caller proceeds to sleep.
 *
 * @param presence  1 = presence detected, 0 = area clear
 * @return ESP_OK always (PUBACK timeout is logged, not fatal)
 */
esp_err_t mqtt_publish_presence(int presence);

/**
 * @brief Stop and destroy the MQTT client, freeing resources.
 */
void mqtt_app_stop(void);
