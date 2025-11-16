/*
 * WiFi Configuration Web Server
 * Provides a web interface for users to configure WiFi credentials
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_http_server.h"
#include "esp_netif.h"

static const char *TAG = "wifi_config_server";

#define AP_SSID "ESP32-Config"
#define AP_PASSWORD "12345678"
#define AP_MAX_CONN 4
#define NVS_WIFI_NAMESPACE "wifi_config"

static httpd_handle_t server = NULL;
static bool wifi_configured = false;
static bool wifi_sta_connected = false;
static char connected_ssid[32] = {0};
static char sta_ip_address[16] = {0};

// HTML page for WiFi configuration
static const char* html_page =
"<!DOCTYPE html>"
"<html>"
"<head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
"<title>ESP32 WiFi Configuration</title>"
"<style>"
"body { font-family: Arial, sans-serif; margin: 0; padding: 20px; background: linear-gradient(135deg, #667eea 0%, #764ba2 100%); min-height: 100vh; }"
".container { max-width: 500px; margin: 0 auto; background: white; padding: 30px; border-radius: 10px; box-shadow: 0 10px 40px rgba(0,0,0,0.2); }"
"h1 { color: #333; text-align: center; margin-bottom: 30px; }"
".form-group { margin-bottom: 20px; }"
"label { display: block; margin-bottom: 8px; color: #555; font-weight: bold; }"
"input[type='text'], input[type='password'] { width: 100%; padding: 12px; border: 2px solid #ddd; border-radius: 5px; font-size: 16px; box-sizing: border-box; transition: border-color 0.3s; }"
"input[type='text']:focus, input[type='password']:focus { outline: none; border-color: #667eea; }"
"button { width: 100%; padding: 14px; background: linear-gradient(135deg, #667eea 0%, #764ba2 100%); color: white; border: none; border-radius: 5px; font-size: 18px; font-weight: bold; cursor: pointer; transition: transform 0.2s; }"
"button:hover { transform: translateY(-2px); box-shadow: 0 5px 15px rgba(0,0,0,0.2); }"
"button:active { transform: translateY(0); }"
".info { background: #e3f2fd; padding: 15px; border-radius: 5px; margin-bottom: 20px; color: #1976d2; }"
".scan-btn { background: linear-gradient(135deg, #11998e 0%, #38ef7d 100%); margin-bottom: 10px; }"
"#networks { max-height: 200px; overflow-y: auto; border: 2px solid #ddd; border-radius: 5px; margin-bottom: 20px; display: none; }"
".network-item { padding: 12px; border-bottom: 1px solid #eee; cursor: pointer; transition: background 0.2s; }"
".network-item:hover { background: #f5f5f5; }"
".network-item:last-child { border-bottom: none; }"
".signal { float: right; color: #666; }"
"</style>"
"</head>"
"<body>"
"<div class='container'>"
"<h1>🌐 WiFi Configuration</h1>"
"<div class='info'>Connect your ESP32 to your WiFi network by entering the credentials below.</div>"
"<button class='scan-btn' onclick='scanNetworks()'>📡 Scan WiFi Networks</button>"
"<div id='networks'></div>"
"<form onsubmit='return submitForm()'>"
"<div class='form-group'>"
"<label for='ssid'>WiFi Name (SSID):</label>"
"<input type='text' id='ssid' name='ssid' required placeholder='Enter WiFi SSID'>"
"</div>"
"<div class='form-group'>"
"<label for='password'>Password:</label>"
"<input type='password' id='password' name='password' required placeholder='Enter WiFi Password'>"
"</div>"
"<button type='submit'>💾 Save & Connect</button>"
"</form>"
"</div>"
"<script>"
"let checkInterval = null;"
"function scanNetworks() {"
"  fetch('/scan').then(r => r.json()).then(data => {"
"    const div = document.getElementById('networks');"
"    div.innerHTML = '';"
"    if(data.networks && data.networks.length > 0) {"
"      data.networks.forEach(net => {"
"        const item = document.createElement('div');"
"        item.className = 'network-item';"
"        item.innerHTML = net.ssid + '<span class=\"signal\">📶 ' + net.rssi + ' dBm</span>';"
"        item.onclick = () => { document.getElementById('ssid').value = net.ssid; };"
"        div.appendChild(item);"
"      });"
"      div.style.display = 'block';"
"    } else {"
"      div.innerHTML = '<div class=\"network-item\">No networks found</div>';"
"      div.style.display = 'block';"
"    }"
"  }).catch(e => alert('Scan failed'));"
"}"
"function checkStatus() {"
"  fetch('/status').then(r => r.json()).then(data => {"
"    if(data.connected) {"
"      clearInterval(checkInterval);"
"      document.body.innerHTML = '<div class=\"container\">' +"
"        '<h1 style=\"color:#4CAF50\">✅ 連線成功!</h1>' +"
"        '<div style=\"background:#e8f5e9;padding:20px;border-radius:5px;margin:20px 0\">' +"
"        '<p><strong>已連接到:</strong> ' + data.ssid + '</p>' +"
"        '<p><strong>IP 位址:</strong> ' + data.ip + '</p>' +"
"        '<p style=\"margin-top:15px;\">您現在可以透過以下網址訪問此介面:<br>' +"
"        '<a href=\"http://' + data.ip + '\" style=\"color:#1976d2;font-size:18px;font-weight:bold\">http://' + data.ip + '</a></p>' +"
"        '</div>' +"
"        '<button onclick=\"location.reload()\">🔄 重新配置 WiFi</button>' +"
"        '</div>';"
"    }"
"  }).catch(e => console.log('Checking status...'));"
"}"
"function submitForm() {"
"  const ssid = document.getElementById('ssid').value;"
"  const password = document.getElementById('password').value;"
"  fetch('/connect', {"
"    method: 'POST',"
"    headers: {'Content-Type': 'application/x-www-form-urlencoded'},"
"    body: 'ssid=' + encodeURIComponent(ssid) + '&password=' + encodeURIComponent(password)"
"  }).then(r => r.text()).then(msg => {"
"    document.body.innerHTML = '<div class=\"container\"><h1>⏳ 正在連接...</h1><p style=\"text-align:center;\">ESP32 正在連接到 <strong>' + ssid + '</strong><br>請稍候,連線成功後會自動顯示結果...</p></div>';"
"    checkInterval = setInterval(checkStatus, 2000);"
"  }).catch(e => alert('Failed to save configuration'));"
"  return false;"
"}"
"</script>"
"</body>"
"</html>";

// Success page
static const char* success_page =
"<!DOCTYPE html><html><head><meta charset='UTF-8'><title>Success</title></head>"
"<body><h1>Configuration Saved!</h1><p>ESP32 will now connect to your WiFi network.</p></body></html>";

// Handler for the root page
static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, html_page, strlen(html_page));
    return ESP_OK;
}

// Handler for WiFi scan
static esp_err_t scan_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Starting WiFi scan...");

    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false
    };

    esp_err_t ret = esp_wifi_scan_start(&scan_config, true);
    if (ret != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Scan failed");
        return ESP_FAIL;
    }

    uint16_t ap_count = 0;
    esp_wifi_scan_get_ap_num(&ap_count);

    wifi_ap_record_t *ap_list = (wifi_ap_record_t *)malloc(sizeof(wifi_ap_record_t) * ap_count);
    if (!ap_list) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Memory allocation failed");
        return ESP_FAIL;
    }

    esp_wifi_scan_get_ap_records(&ap_count, ap_list);

    // Build JSON response
    char *response = (char *)malloc(4096);
    if (!response) {
        free(ap_list);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Memory allocation failed");
        return ESP_FAIL;
    }

    strcpy(response, "{\"networks\":[");
    for (int i = 0; i < ap_count && i < 20; i++) {
        char item[128];
        snprintf(item, sizeof(item), "%s{\"ssid\":\"%s\",\"rssi\":%d}",
                 i > 0 ? "," : "", ap_list[i].ssid, ap_list[i].rssi);
        strcat(response, item);
    }
    strcat(response, "]}");

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, response, strlen(response));

    free(ap_list);
    free(response);
    return ESP_OK;
}

// Handler for WiFi connection
static esp_err_t connect_handler(httpd_req_t *req)
{
    char content[256];
    int ret = httpd_req_recv(req, content, sizeof(content));
    if (ret <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid request");
        return ESP_FAIL;
    }
    content[ret] = '\0';

    // Parse SSID and password
    char ssid[32] = {0};
    char password[64] = {0};

    char *ssid_start = strstr(content, "ssid=");
    char *pwd_start = strstr(content, "password=");

    if (ssid_start && pwd_start) {
        ssid_start += 5; // Skip "ssid="
        char *ssid_end = strchr(ssid_start, '&');
        if (ssid_end) {
            int len = ssid_end - ssid_start;
            if (len > 31) len = 31;
            strncpy(ssid, ssid_start, len);
            // URL decode
            for (int i = 0; i < len; i++) {
                if (ssid[i] == '+') ssid[i] = ' ';
            }
        }

        pwd_start += 9; // Skip "password="
        int pwd_len = strlen(pwd_start);
        if (pwd_len > 63) pwd_len = 63;
        strncpy(password, pwd_start, pwd_len);
        // URL decode
        for (int i = 0; i < pwd_len; i++) {
            if (password[i] == '+') password[i] = ' ';
        }
    }

    ESP_LOGI(TAG, "Received WiFi config - SSID: %s", ssid);

    // Save to NVS
    nvs_handle_t nvs_handle;
    ret = nvs_open(NVS_WIFI_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (ret == ESP_OK) {
        nvs_set_str(nvs_handle, "ssid", ssid);
        nvs_set_str(nvs_handle, "password", password);
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
        wifi_configured = true;
        ESP_LOGI(TAG, "WiFi credentials saved to NVS");
    }

    httpd_resp_send(req, "OK", 2);

    // Trigger WiFi connection immediately
    wifi_config_t wifi_config = {0};
    strncpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char*)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;

    ESP_LOGI(TAG, "Configuring WiFi STA and connecting...");
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    esp_wifi_connect();

    return ESP_OK;
}

// Handler for WiFi status check
static esp_err_t status_handler(httpd_req_t *req)
{
    char response[256];

    snprintf(response, sizeof(response),
             "{\"connected\":%s,\"ssid\":\"%s\",\"ip\":\"%s\"}",
             wifi_sta_connected ? "true" : "false",
             connected_ssid,
             sta_ip_address);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, response, strlen(response));

    return ESP_OK;
}

// URI handlers
static const httpd_uri_t root_uri = {
    .uri = "/",
    .method = HTTP_GET,
    .handler = root_handler,
    .user_ctx = NULL
};

static const httpd_uri_t scan_uri = {
    .uri = "/scan",
    .method = HTTP_GET,
    .handler = scan_handler,
    .user_ctx = NULL
};

static const httpd_uri_t connect_uri = {
    .uri = "/connect",
    .method = HTTP_POST,
    .handler = connect_handler,
    .user_ctx = NULL
};

static const httpd_uri_t status_uri = {
    .uri = "/status",
    .method = HTTP_GET,
    .handler = status_handler,
    .user_ctx = NULL
};

// Start web server
esp_err_t start_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = 8;

    ESP_LOGI(TAG, "Starting web server on port: %d", config.server_port);
    if (httpd_start(&server, &config) == ESP_OK) {
        httpd_register_uri_handler(server, &root_uri);
        httpd_register_uri_handler(server, &scan_uri);
        httpd_register_uri_handler(server, &connect_uri);
        httpd_register_uri_handler(server, &status_uri);
        ESP_LOGI(TAG, "Web server started successfully");
        return ESP_OK;
    }

    ESP_LOGE(TAG, "Failed to start web server");
    return ESP_FAIL;
}

// Stop web server
void stop_webserver(void)
{
    if (server) {
        httpd_stop(server);
        server = NULL;
        ESP_LOGI(TAG, "Web server stopped");
    }
}

// WiFi event handler for AP mode
static void wifi_event_handler_ap(void* arg, esp_event_base_t event_base,
                                   int32_t event_id, void* event_data)
{
    if (event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "Station "MACSTR" joined, AID=%d",
                 MAC2STR(event->mac), event->aid);
    } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "Station "MACSTR" left, AID=%d",
                 MAC2STR(event->mac), event->aid);
    }
}

// Initialize WiFi in APSTA mode
esp_err_t wifi_init_softap(void)
{
    static bool wifi_initialized = false;

    // Create both AP and STA network interfaces
    esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta();

    if (!wifi_initialized) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        ESP_ERROR_CHECK(esp_wifi_init(&cfg));

        ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                            ESP_EVENT_ANY_ID,
                                                            &wifi_event_handler_ap,
                                                            NULL,
                                                            NULL));
        wifi_initialized = true;
    }

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = AP_SSID,
            .ssid_len = strlen(AP_SSID),
            .channel = 1,
            .password = AP_PASSWORD,
            .max_connection = AP_MAX_CONN,
            .authmode = WIFI_AUTH_WPA2_PSK
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi APSTA started. SSID:%s password:%s", AP_SSID, AP_PASSWORD);
    ESP_LOGI(TAG, "Connect to this AP and navigate to http://192.168.4.1");

    return ESP_OK;
}

// Check if WiFi credentials are stored in NVS
bool wifi_config_load_from_nvs(char *ssid, char *password)
{
    nvs_handle_t nvs_handle;
    esp_err_t ret = nvs_open(NVS_WIFI_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (ret != ESP_OK) {
        return false;
    }

    size_t ssid_len = 32;
    size_t pwd_len = 64;

    ret = nvs_get_str(nvs_handle, "ssid", ssid, &ssid_len);
    if (ret != ESP_OK) {
        nvs_close(nvs_handle);
        return false;
    }

    ret = nvs_get_str(nvs_handle, "password", password, &pwd_len);
    nvs_close(nvs_handle);

    return (ret == ESP_OK);
}

// Check if WiFi is configured
bool is_wifi_configured(void)
{
    return wifi_configured;
}

// Update WiFi connection status
void wifi_config_update_status(bool connected, const char *ssid, const char *ip)
{
    wifi_sta_connected = connected;
    if (ssid) {
        strncpy(connected_ssid, ssid, sizeof(connected_ssid) - 1);
        connected_ssid[sizeof(connected_ssid) - 1] = '\0';
    }
    if (ip) {
        strncpy(sta_ip_address, ip, sizeof(sta_ip_address) - 1);
        sta_ip_address[sizeof(sta_ip_address) - 1] = '\0';
    }
    ESP_LOGI(TAG, "WiFi status updated: connected=%d, ssid=%s, ip=%s",
             connected, connected_ssid, sta_ip_address);
}
