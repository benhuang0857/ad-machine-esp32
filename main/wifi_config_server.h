/*
 * WiFi Configuration Web Server Header
 */

#pragma once

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the web server for WiFi configuration
 *
 * @return ESP_OK on success
 */
esp_err_t start_webserver(void);

/**
 * @brief Stop the web server
 */
void stop_webserver(void);

/**
 * @brief Initialize WiFi in AP mode for configuration
 *
 * @return ESP_OK on success
 */
esp_err_t wifi_init_softap(void);

/**
 * @brief Load WiFi credentials from NVS
 *
 * @param ssid Buffer to store SSID (min 32 bytes)
 * @param password Buffer to store password (min 64 bytes)
 * @return true if credentials found, false otherwise
 */
bool wifi_config_load_from_nvs(char *ssid, char *password);

/**
 * @brief Check if WiFi has been configured via web interface
 *
 * @return true if configured, false otherwise
 */
bool is_wifi_configured(void);

/**
 * @brief Update WiFi connection status for web interface
 *
 * @param connected Whether WiFi is connected
 * @param ssid Connected SSID
 * @param ip IP address
 */
void wifi_config_update_status(bool connected, const char *ssid, const char *ip);

#ifdef __cplusplus
}
#endif
