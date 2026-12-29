#include <stdatomic.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include "esp_log.h"

#define ROOT "zoey/v1/lamp/"
#define LED CONFIG_ZOEY_GPIO
#ifdef CONFIG_ZOEY_ACTIVE_LOW
#define INVERT 1
#else
#define INVERT 0
#endif

static esp_mqtt_client_handle_t client;
static atomic_bool started;
static const char *level(void) { return gpio_get_level(LED) ^ INVERT ? "ON" : "OFF"; }
static void report(void) { esp_mqtt_client_publish(client, ROOT "state", level(), 0, 0, 0); }

static void mqtt_event(void *arg, esp_event_base_t base, int32_t id, void *event)
{
    esp_mqtt_event_handle_t e = event;
    if (id == MQTT_EVENT_CONNECTED) {
        esp_mqtt_client_subscribe(client, ROOT "set", 1);
        report();
    } else if (id == MQTT_EVENT_DATA) {
        if (e->retain || e->current_data_offset || e->data_len != e->total_data_len ||
            e->topic_len != strlen(ROOT "set") || memcmp(e->topic, ROOT "set", e->topic_len)) return;
        const bool on = e->data_len == 35 && !memcmp(e->data + 32, ":ON", 3);
        if (!on && !(e->data_len == 36 && !memcmp(e->data + 32, ":OFF", 4))) return;
        char ack[40];
        for (int i = 0; i < 32; i++)
            if (!e->data[i] || !strchr("0123456789abcdef", e->data[i])) return;
        memcpy(ack, e->data, 33);
        esp_err_t err = gpio_set_level(LED, on ^ INVERT);
        strcpy(ack + 33, err == ESP_OK ? level() : "ERROR");
        esp_mqtt_client_publish(client, ROOT "ack", ack, 0, 1, 0);
        report();
    }
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *event)
{
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED))
        esp_wifi_connect();
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP && !started) {
        ESP_ERROR_CHECK(esp_mqtt_client_start(client));
        started = true;
    }
}

void app_main(void)
{
    if (!strlen(CONFIG_ZOEY_SSID) || !strlen(CONFIG_ZOEY_BROKER)) {
        ESP_LOGE("Zoey", "Configure Wi-Fi and MQTT in menuconfig");
        return;
    }
    ESP_ERROR_CHECK(gpio_reset_pin(LED));
    ESP_ERROR_CHECK(gpio_set_direction(LED, GPIO_MODE_INPUT_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(LED, INVERT));
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    wifi_config_t wifi = { .sta = { .ssid = CONFIG_ZOEY_SSID, .password = CONFIG_ZOEY_PASS } };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi));
    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = CONFIG_ZOEY_BROKER,
        .credentials.client_id = "zoey-c3-lamp",
        .credentials.username = CONFIG_ZOEY_USER[0] ? CONFIG_ZOEY_USER : NULL,
        .credentials.authentication.password = CONFIG_ZOEY_SECRET[0] ? CONFIG_ZOEY_SECRET : NULL,
        .session.last_will = { .topic = ROOT "state", .msg = "OFFLINE", .qos = 1 }
    };
    client = esp_mqtt_client_init(&cfg);
    ESP_ERROR_CHECK(esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_start());
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(3000));
        if (started) report();
    }
}
