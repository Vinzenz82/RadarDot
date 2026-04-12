#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "wifi_prov.h"
#include "app_mqtt.h"      /* Our interface header (INCLUDE_DIRS "." takes priority) */
#include "sensor.h"

static const char *TAG = "PRES_MAIN";

#define BOOT_BUTTON_GPIO    GPIO_NUM_9
#define BOOT_BUTTON_HOLD_MS 5000UL
#define SENSOR_GPIO         GPIO_NUM_2

/**
 * @brief Check if the BOOT button (GPIO 9) is held for >5 seconds at boot.
 *
 * GPIO 9 is active LOW (pulled HIGH by hardware).
 * Returns true if the button is still pressed after BOOT_BUTTON_HOLD_MS.
 */
static bool boot_button_long_press(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BOOT_BUTTON_GPIO),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);

    if (gpio_get_level(BOOT_BUTTON_GPIO) != 0) {
        return false; /* Not pressed */
    }

    ESP_LOGI(TAG, "BOOT button held, waiting %lu ms for long-press...",
             BOOT_BUTTON_HOLD_MS);
    vTaskDelay(pdMS_TO_TICKS(BOOT_BUTTON_HOLD_MS));

    return (gpio_get_level(BOOT_BUTTON_GPIO) == 0);
}

/**
 * @brief Enter deep sleep, arming GPIO 2 wakeup on the opposite edge.
 *
 * On ESP32-C3, esp_deep_sleep_enable_gpio_wakeup() supports only one polarity
 * per pin. To catch both edges (presence↔clear), we invert polarity each cycle:
 *   - GPIO 2 currently HIGH (presence) → wake on LOW (clear event)
 *   - GPIO 2 currently LOW  (clear)    → wake on HIGH (presence event)
 */
static void enter_deep_sleep_gpio2(void)
{
    int current_level = gpio_get_level(SENSOR_GPIO);
    esp_deepsleep_gpio_wake_up_mode_t wake_mode =
        (current_level == 1) ? ESP_GPIO_WAKEUP_GPIO_LOW
                             : ESP_GPIO_WAKEUP_GPIO_HIGH;

    ESP_LOGI(TAG, "Deep sleep: GPIO %d = %d, arming wake on %s",
             SENSOR_GPIO, current_level,
             (wake_mode == ESP_GPIO_WAKEUP_GPIO_HIGH) ? "HIGH" : "LOW");

    ESP_ERROR_CHECK(esp_deep_sleep_enable_gpio_wakeup(
        (1ULL << SENSOR_GPIO), wake_mode));

    ESP_LOGI(TAG, "Entering deep sleep...");
    esp_deep_sleep_start(); /* does not return */
}

void app_main(void)
{
    ESP_LOGI(TAG, "RadarDot booting...");

    /* 1. Log wakeup cause */
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    if (cause == ESP_SLEEP_WAKEUP_GPIO) {
        ESP_LOGI(TAG, "Woke from deep sleep via GPIO");
    } else {
        ESP_LOGI(TAG, "Normal boot (wakeup cause=%d)", (int)cause);
    }

    /* 2. Check long-press on GPIO 9 (BOOT): erase NVS credentials if held >5s */
    if (boot_button_long_press()) {
        ESP_LOGW(TAG, "Long press detected: erasing NVS credentials...");
        nvs_flash_erase();
    }

    /* 3. Initialize NVS */
    esp_err_t nvs_ret = nvs_flash_init();
    if (nvs_ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        nvs_ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_ret);

    /* 4. Initialize sensor GPIO */
    sensor_init();

    /* 5. Initialize Wi-Fi stack and connect / provision
     *    (may enter deep sleep on failure or provisioning timeout) */
    wifi_prov_init_stack();
    ESP_ERROR_CHECK(wifi_prov_connect_or_provision());

    /* 6. Start MQTT client (may enter deep sleep on failure) */
    ESP_ERROR_CHECK(mqtt_app_start());

    /* 7. Read sensor state */
    int presence = sensor_read();
    ESP_LOGI(TAG, "Presence state: %d (%s)", presence,
             presence ? "presence detected" : "area clear");

    /* 8. Publish MQTT message and wait for PUBACK */
    mqtt_publish_presence(presence);

    /* 9. Clean up MQTT */
    mqtt_app_stop();

    /* 10. Enter deep sleep, wake on next GPIO 2 edge */
    enter_deep_sleep_gpio2();
    /* does not return */
}
