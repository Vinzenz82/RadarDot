#include "app_mqtt.h"          /* Our interface header (resolved via INCLUDE_DIRS ".") */
#include <mqtt_client.h>       /* ESP-IDF MQTT client API (system include path)        */
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "sdkconfig.h"

#if CONFIG_MQTT_USE_SSL
#include "esp_crt_bundle.h"
#endif

static const char *TAG = "PRES_MQTT";

static esp_mqtt_client_handle_t s_client           = NULL;
static EventGroupHandle_t       s_mqtt_event_group = NULL;
static int                      s_pending_msg_id   = -1;

#define MQTT_CONNECTED_BIT   BIT0
#define MQTT_PUBLISHED_BIT   BIT1
#define MQTT_ERROR_BIT       BIT2

static void mqtt_event_handler(void *handler_args,
                                esp_event_base_t base,
                                int32_t event_id,
                                void *event_data)
{
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT connected");
            xEventGroupSetBits(s_mqtt_event_group, MQTT_CONNECTED_BIT);
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "MQTT disconnected");
            break;
        case MQTT_EVENT_PUBLISHED:
            if (event->msg_id == s_pending_msg_id) {
                ESP_LOGI(TAG, "PUBACK received for msg_id=%d", event->msg_id);
                xEventGroupSetBits(s_mqtt_event_group, MQTT_PUBLISHED_BIT);
            }
            break;
        case MQTT_EVENT_ERROR:
            ESP_LOGE(TAG, "MQTT error type=%d",
                     event->error_handle->error_type);
            xEventGroupSetBits(s_mqtt_event_group, MQTT_ERROR_BIT);
            break;
        default:
            break;
    }
}

esp_err_t mqtt_app_start(void)
{
    s_mqtt_event_group = xEventGroupCreate();

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker = {
            .address = {
                .uri  = CONFIG_MQTT_BROKER_URL,
                .port = CONFIG_MQTT_PORT,
            },
#if CONFIG_MQTT_USE_SSL
            .verification = {
                .crt_bundle_attach = esp_crt_bundle_attach,
            },
#endif
        },
        .credentials = {
            .username  = CONFIG_MQTT_USERNAME,
            .client_id = CONFIG_MQTT_CLIENT_ID,
            .authentication = {
                .password = CONFIG_MQTT_PASSWORD,
            },
        },
        .network = {
            .timeout_ms = 30000,
        },
    };

    for (int attempt = 1; attempt <= 3; attempt++) {
        ESP_LOGI(TAG, "MQTT connect attempt %d/3", attempt);

        s_client = esp_mqtt_client_init(&mqtt_cfg);
        if (!s_client) {
            ESP_LOGE(TAG, "Failed to create MQTT client");
            continue;
        }

        esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID,
                                       mqtt_event_handler, NULL);
        xEventGroupClearBits(s_mqtt_event_group,
                             MQTT_CONNECTED_BIT | MQTT_ERROR_BIT);

        if (esp_mqtt_client_start(s_client) != ESP_OK) {
            ESP_LOGE(TAG, "esp_mqtt_client_start failed");
            esp_mqtt_client_destroy(s_client);
            s_client = NULL;
            continue;
        }

        EventBits_t bits = xEventGroupWaitBits(
            s_mqtt_event_group,
            MQTT_CONNECTED_BIT | MQTT_ERROR_BIT,
            pdFALSE, pdFALSE,
            pdMS_TO_TICKS(30000));

        if (bits & MQTT_CONNECTED_BIT) {
            ESP_LOGI(TAG, "MQTT client connected");
            return ESP_OK;
        }

        ESP_LOGW(TAG, "MQTT connection attempt %d failed", attempt);
        esp_mqtt_client_stop(s_client);
        esp_mqtt_client_destroy(s_client);
        s_client = NULL;
    }

    ESP_LOGE(TAG, "All MQTT connection attempts failed, entering deep sleep 60s");
    esp_sleep_enable_timer_wakeup(60ULL * 1000000ULL);
    esp_deep_sleep_start(); /* does not return */
    return ESP_FAIL;        /* unreachable */
}

esp_err_t mqtt_publish_presence(int presence)
{
    if (!s_client) {
        ESP_LOGE(TAG, "MQTT client not initialized");
        return ESP_FAIL;
    }

    const char *payload = presence ? "1" : "0";
    xEventGroupClearBits(s_mqtt_event_group, MQTT_PUBLISHED_BIT);

    s_pending_msg_id = esp_mqtt_client_publish(
        s_client,
        CONFIG_MQTT_TOPIC,
        payload,
        0,  /* len=0: use strlen */
        1,  /* QoS 1 */
        1   /* retain=true */
    );

    if (s_pending_msg_id < 0) {
        ESP_LOGE(TAG, "Publish failed (msg_id=%d)", s_pending_msg_id);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Published '%s' to '%s' (msg_id=%d), waiting for PUBACK...",
             payload, CONFIG_MQTT_TOPIC, s_pending_msg_id);

    EventBits_t bits = xEventGroupWaitBits(
        s_mqtt_event_group,
        MQTT_PUBLISHED_BIT,
        pdFALSE, pdFALSE,
        pdMS_TO_TICKS(10000)); /* 10 s timeout */

    if (!(bits & MQTT_PUBLISHED_BIT)) {
        ESP_LOGE(TAG, "PUBACK timeout (10s) for msg_id=%d", s_pending_msg_id);
        /* Per spec: log error, proceed to deep sleep anyway */
    } else {
        ESP_LOGI(TAG, "PUBACK confirmed for msg_id=%d", s_pending_msg_id);
    }

    return ESP_OK; /* always OK per spec */
}

void mqtt_app_stop(void)
{
    if (s_client) {
        esp_mqtt_client_stop(s_client);
        esp_mqtt_client_destroy(s_client);
        s_client = NULL;
    }
    if (s_mqtt_event_group) {
        vEventGroupDelete(s_mqtt_event_group);
        s_mqtt_event_group = NULL;
    }
}
