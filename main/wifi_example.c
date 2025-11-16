/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "string.h"
#include "basic_freertos_smp_usage.h"
#include "wifi_config_server.h"

static const char *TAG = "wifi example";

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
#define MAXIMUM_RETRY      5

static EventGroupHandle_t s_wifi_event_group;
static int s_retry_num = 0;

static void event_handler(void* arg, esp_event_base_t event_base,
                          int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry_num < MAXIMUM_RETRY) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "retry to connect to the AP");
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
        ESP_LOGI(TAG,"connect to the AP fail");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

        // Update web server status
        wifi_config_t wifi_config;
        if (esp_wifi_get_config(WIFI_IF_STA, &wifi_config) == ESP_OK) {
            char ip_str[16];
            snprintf(ip_str, sizeof(ip_str), IPSTR, IP2STR(&event->ip_info.ip));
            wifi_config_update_status(true, (char*)wifi_config.sta.ssid, ip_str);
        }
    }
}

// Initialize event handlers for STA mode (call once)
static void wifi_init_sta_handlers(void)
{
    static bool initialized = false;
    if (initialized) return;

    s_wifi_event_group = xEventGroupCreate();

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_got_ip));
    initialized = true;
}

static void wifi_init_sta(const char* ssid, const char* password)
{
    wifi_config_t wifi_config = {
        .sta = {
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .capable = true,
                .required = false
            },
        },
    };

    strncpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char*)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);

    // Configure STA settings (mode already set by wifi_init_softap)
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config) );

    ESP_LOGI(TAG, "wifi_init_sta finished. Connecting in background...");

    // Don't wait here - let it connect in background
    // Connection status will be updated via event handler
}

int comp_wifi_connect_func(int argc, char **argv)
{
    if (argc != 3) {
        ESP_LOGE(TAG, "Usage: wifi_connect <ssid> <password>");
        return -1;
    }

    static bool nvs_initialized = false;
    if (!nvs_initialized) {
        esp_err_t ret = nvs_flash_init();
        if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            ESP_ERROR_CHECK(nvs_flash_erase());
            ret = nvs_flash_init();
        }
        ESP_ERROR_CHECK(ret);
        nvs_initialized = true;
    }

    ESP_LOGI(TAG, "Connecting to WiFi SSID: %s", argv[1]);
    wifi_init_sta(argv[1], argv[2]);

    return 0;
}

int comp_wifi_scan_func(int argc, char **argv)
{
    static bool nvs_initialized = false;
    if (!nvs_initialized) {
        esp_err_t ret = nvs_flash_init();
        if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            ESP_ERROR_CHECK(nvs_flash_erase());
            ret = nvs_flash_init();
        }
        ESP_ERROR_CHECK(ret);
        nvs_initialized = true;
    }

    static bool netif_initialized = false;
    if (!netif_initialized) {
        ESP_ERROR_CHECK(esp_netif_init());
        
        esp_err_t ret = esp_event_loop_create_default();
        if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
            ESP_ERROR_CHECK(ret);
        }
        
        esp_netif_create_default_wifi_sta();
        netif_initialized = true;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Starting WiFi scan...");

    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false
    };

    ESP_ERROR_CHECK(esp_wifi_scan_start(&scan_config, true));

    uint16_t ap_count = 0;
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_count));

    wifi_ap_record_t *ap_list = (wifi_ap_record_t *)malloc(sizeof(wifi_ap_record_t) * ap_count);
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_list));

    ESP_LOGI(TAG, "Found %d access points:", ap_count);
    for (int i = 0; i < ap_count; i++) {
        ESP_LOGI(TAG, "SSID: %s, RSSI: %d, Channel: %d", 
                 ap_list[i].ssid, ap_list[i].rssi, ap_list[i].primary);
    }

    free(ap_list);
    return 0;
}

int comp_wifi_status_func(int argc, char **argv)
{
    wifi_ap_record_t ap_info;
    wifi_config_t wifi_config;

    esp_err_t ret = esp_wifi_get_config(WIFI_IF_STA, &wifi_config);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Current WiFi Config - SSID: %s", wifi_config.sta.ssid);

        ret = esp_wifi_sta_get_ap_info(&ap_info);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Connected to: %s, RSSI: %d, Channel: %d",
                     ap_info.ssid, ap_info.rssi, ap_info.primary);
        } else {
            ESP_LOGI(TAG, "Not connected to any access point");
        }
    } else {
        ESP_LOGI(TAG, "WiFi not configured");
    }

    return 0;
}

int comp_wifi_reset_func(int argc, char **argv)
{
    ESP_LOGI(TAG, "Resetting WiFi configuration...");

    nvs_handle_t nvs_handle;
    esp_err_t ret = nvs_open("wifi_config", NVS_READWRITE, &nvs_handle);
    if (ret == ESP_OK) {
        nvs_erase_all(nvs_handle);
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
        ESP_LOGI(TAG, "WiFi configuration cleared. Please restart the device.");
    } else {
        ESP_LOGE(TAG, "Failed to clear WiFi configuration");
    }

    return 0;
}

// Task to monitor and connect to WiFi when configured
static void wifi_connect_task(void *pvParameters)
{
    char ssid[32] = {0};
    char password[64] = {0};

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(3000)); // Check every 3 seconds

        if (wifi_config_load_from_nvs(ssid, password)) {
            // Check if we're not already connected
            wifi_ap_record_t ap_info;
            if (esp_wifi_sta_get_ap_info(&ap_info) != ESP_OK) {
                ESP_LOGI(TAG, "Credentials found in NVS, attempting to connect to: %s", ssid);

                // Configure STA mode
                wifi_config_t wifi_config = {0};
                strncpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
                strncpy((char*)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
                wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
                wifi_config.sta.pmf_cfg.capable = true;
                wifi_config.sta.pmf_cfg.required = false;

                ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
                ESP_ERROR_CHECK(esp_wifi_connect());

                break; // Exit task after connection attempt
            }
        }
    }

    vTaskDelete(NULL);
}

esp_err_t wifi_connect_auto(void)
{
    static bool nvs_initialized = false;
    if (!nvs_initialized) {
        esp_err_t ret = nvs_flash_init();
        if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            ESP_ERROR_CHECK(nvs_flash_erase());
            ret = nvs_flash_init();
        }
        ESP_ERROR_CHECK(ret);
        nvs_initialized = true;
    }

    // Try to load WiFi credentials from NVS
    char ssid[32] = {0};
    char password[64] = {0};

    // Initialize network interface first
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(ret);
    }

    if (wifi_config_load_from_nvs(ssid, password)) {
        ESP_LOGI(TAG, "Found saved WiFi credentials, connecting to: %s", ssid);

        // Start APSTA mode
        ESP_ERROR_CHECK(wifi_init_softap());

        // Initialize STA event handlers
        wifi_init_sta_handlers();

        // Start web server
        ESP_ERROR_CHECK(start_webserver());

        // Then connect to WiFi
        wifi_init_sta(ssid, password);

        return ESP_OK;
    } else {
        ESP_LOGI(TAG, "No saved WiFi credentials found");
        ESP_LOGI(TAG, "Starting WiFi configuration mode...");
        ESP_LOGI(TAG, "Connect to AP: ESP32-Config (password: 12345678)");
        ESP_LOGI(TAG, "Then open http://192.168.4.1 in your browser");

        // Start APSTA mode for configuration
        ESP_ERROR_CHECK(wifi_init_softap());

        // Initialize STA event handlers
        wifi_init_sta_handlers();

        // Start web server
        ESP_ERROR_CHECK(start_webserver());

        // Start background task to monitor for WiFi configuration
        xTaskCreate(wifi_connect_task, "wifi_connect", 4096, NULL, 5, NULL);

        return ESP_OK;
    }
}