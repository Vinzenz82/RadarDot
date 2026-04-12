#include "sensor.h"
#include "driver/gpio.h"
#include "esp_log.h"

#define SENSOR_GPIO     GPIO_NUM_2

static const char *TAG = "PRES_SENSOR";

void sensor_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << SENSOR_GPIO),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    ESP_LOGD(TAG, "Sensor GPIO %d initialized", SENSOR_GPIO);
}

int sensor_read(void)
{
    int level = gpio_get_level(SENSOR_GPIO);
    ESP_LOGI(TAG, "LD2410C OUT = %d (%s)", level, level ? "PRESENCE" : "CLEAR");
    return level;
}
