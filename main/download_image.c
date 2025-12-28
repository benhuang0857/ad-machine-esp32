/*
 * Image Downloader from API
 * Downloads advertisement images from REST API to SD card
 */

#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "esp_log.h"
#include "esp_console.h"
#include "esp_http_client.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_crt_bundle.h"

static const char *TAG = "download_image";

#define API_URL "https://lincha.tw/wp-json/advertisement/v1/list"
#define DOWNLOAD_BUFFER_SIZE (4096)
#define MAX_HTTP_OUTPUT_BUFFER (8192)

// HTTP event handler
static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    switch(evt->event_id) {
        case HTTP_EVENT_ERROR:
            ESP_LOGE(TAG, "HTTP_EVENT_ERROR");
            break;
        case HTTP_EVENT_ON_CONNECTED:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_CONNECTED");
            break;
        case HTTP_EVENT_HEADER_SENT:
            ESP_LOGD(TAG, "HTTP_EVENT_HEADER_SENT");
            break;
        case HTTP_EVENT_ON_HEADER:
            ESP_LOGD(TAG, "HTTP_EVENT_ON_HEADER, key=%s, value=%s", evt->header_key, evt->header_value);
            break;
        case HTTP_EVENT_ON_DATA:
            ESP_LOGD(TAG, "HTTP_EVENT_ON_DATA, len=%d", evt->data_len);
            break;
        case HTTP_EVENT_ON_FINISH:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_FINISH");
            break;
        case HTTP_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "HTTP_EVENT_DISCONNECTED");
            break;
        case HTTP_EVENT_REDIRECT:
            ESP_LOGI(TAG, "HTTP_EVENT_REDIRECT");
            break;
    }
    return ESP_OK;
}

// Function to download API response
static char* download_api_response(void)
{
    char *response_buffer = NULL;
    int response_len = 0;

    esp_http_client_config_t config = {
        .url = API_URL,
        .event_handler = http_event_handler,
        .timeout_ms = 10000,
        .buffer_size = MAX_HTTP_OUTPUT_BUFFER,
        .transport_type = HTTP_TRANSPORT_OVER_SSL,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open HTTP connection: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return NULL;
    }

    int content_length = esp_http_client_fetch_headers(client);
    ESP_LOGI(TAG, "Content-Length: %d", content_length);

    // Allocate buffer for response
    response_buffer = malloc(MAX_HTTP_OUTPUT_BUFFER);
    if (response_buffer == NULL) {
        ESP_LOGE(TAG, "Failed to allocate memory for response");
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Read response
    int total_read_len = 0;
    while (1) {
        int read_len = esp_http_client_read(client, response_buffer + total_read_len,
                                            MAX_HTTP_OUTPUT_BUFFER - total_read_len - 1);
        if (read_len <= 0) {
            break;
        }
        total_read_len += read_len;
        ESP_LOGI(TAG, "Read %d bytes, total: %d", read_len, total_read_len);
    }

    response_buffer[total_read_len] = '\0';
    response_len = total_read_len;

    ESP_LOGI(TAG, "HTTP Status = %d, content_length = %d, response_len = %d",
             esp_http_client_get_status_code(client),
             esp_http_client_get_content_length(client),
             response_len);

    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    return response_buffer;
}

// Function to download image from URL and save to file
static esp_err_t download_image_to_file(const char *url, const char *filename)
{
    esp_err_t ret = ESP_OK;
    FILE *f = NULL;
    char *buffer = NULL;

    ESP_LOGI(TAG, "Downloading image from: %s", url);
    ESP_LOGI(TAG, "Saving to: %s", filename);

    // Configure HTTP client
    esp_http_client_config_t config = {
        .url = url,
        .event_handler = http_event_handler,
        .timeout_ms = 30000,
        .transport_type = HTTP_TRANSPORT_OVER_SSL,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);

    // Open HTTP connection
    ret = esp_http_client_open(client, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open HTTP connection: %s", esp_err_to_name(ret));
        esp_http_client_cleanup(client);
        return ret;
    }

    int content_length = esp_http_client_fetch_headers(client);
    ESP_LOGI(TAG, "Image size: %d bytes", content_length);

    // Open file for writing
    f = fopen(filename, "wb");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for writing: %s", filename);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    // Allocate buffer for downloading
    buffer = malloc(DOWNLOAD_BUFFER_SIZE);
    if (buffer == NULL) {
        ESP_LOGE(TAG, "Failed to allocate download buffer");
        fclose(f);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_ERR_NO_MEM;
    }

    // Download and write to file
    int total_read_len = 0;
    while (1) {
        int read_len = esp_http_client_read(client, buffer, DOWNLOAD_BUFFER_SIZE);
        if (read_len <= 0) {
            break;
        }

        size_t written = fwrite(buffer, 1, read_len, f);
        if (written != read_len) {
            ESP_LOGE(TAG, "Failed to write to file");
            ret = ESP_FAIL;
            break;
        }

        total_read_len += read_len;

        // Print progress every 10KB
        if (total_read_len % 10240 == 0 || read_len < DOWNLOAD_BUFFER_SIZE) {
            ESP_LOGI(TAG, "Downloaded: %d bytes", total_read_len);
        }
    }

    // Cleanup
    free(buffer);
    fclose(f);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Successfully downloaded %d bytes to %s", total_read_len, filename);
    } else {
        ESP_LOGE(TAG, "Failed to download image");
    }

    return ret;
}

// Extract filename from URL
static void extract_filename_from_url(const char *url, char *filename, size_t max_len)
{
    const char *last_slash = strrchr(url, '/');
    if (last_slash != NULL && *(last_slash + 1) != '\0') {
        snprintf(filename, max_len, "/sdcard/%s", last_slash + 1);
    } else {
        // Generate a default filename
        snprintf(filename, max_len, "/sdcard/image_%ld.jpg", (long)time(NULL));
    }
}

// Main function to download images from API
static esp_err_t download_images_from_api(void)
{
    char *api_response = NULL;
    cJSON *json = NULL;
    esp_err_t ret = ESP_OK;

    ESP_LOGI(TAG, "Starting image download from API...");

    // Download API response
    api_response = download_api_response();
    if (api_response == NULL) {
        ESP_LOGE(TAG, "Failed to download API response");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "API Response: %s", api_response);

    // Parse JSON
    json = cJSON_Parse(api_response);
    if (json == NULL) {
        ESP_LOGE(TAG, "Failed to parse JSON");
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL) {
            ESP_LOGE(TAG, "Error before: %s", error_ptr);
        }
        free(api_response);
        return ESP_FAIL;
    }

    // Check if success
    cJSON *success = cJSON_GetObjectItem(json, "success");
    if (!cJSON_IsBool(success) || !cJSON_IsTrue(success)) {
        ESP_LOGE(TAG, "API returned success=false");
        cJSON_Delete(json);
        free(api_response);
        return ESP_FAIL;
    }

    // Get data array
    cJSON *data = cJSON_GetObjectItem(json, "data");
    if (!cJSON_IsArray(data)) {
        ESP_LOGE(TAG, "Data is not an array");
        cJSON_Delete(json);
        free(api_response);
        return ESP_FAIL;
    }

    int count = cJSON_GetArraySize(data);
    ESP_LOGI(TAG, "Found %d advertisement(s)", count);

    // Iterate through each advertisement
    for (int i = 0; i < count; i++) {
        cJSON *item = cJSON_GetArrayItem(data, i);
        if (item == NULL) continue;

        // Get title
        cJSON *title = cJSON_GetObjectItem(item, "title");
        const char *title_str = cJSON_IsString(title) ? title->valuestring : "Unknown";

        // Get image object
        cJSON *image = cJSON_GetObjectItem(item, "image");
        if (!cJSON_IsObject(image)) {
            ESP_LOGW(TAG, "No image object for '%s'", title_str);
            continue;
        }

        // Get image URL
        cJSON *url = cJSON_GetObjectItem(image, "url");
        if (!cJSON_IsString(url) || url->valuestring == NULL) {
            ESP_LOGW(TAG, "No image URL for '%s'", title_str);
            continue;
        }

        ESP_LOGI(TAG, "Processing '%s' - %s", title_str, url->valuestring);

        // Extract filename and download
        char filename[256];
        extract_filename_from_url(url->valuestring, filename, sizeof(filename));

        esp_err_t download_ret = download_image_to_file(url->valuestring, filename);
        if (download_ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to download image for '%s'", title_str);
            ret = ESP_FAIL;  // Mark as failed but continue with other images
        } else {
            ESP_LOGI(TAG, "Successfully downloaded image for '%s'", title_str);
        }

        // Small delay between downloads
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // Cleanup
    cJSON_Delete(json);
    free(api_response);

    ESP_LOGI(TAG, "Image download process completed");
    return ret;
}

// Console command handler
static int download_image_cmd(int argc, char **argv)
{
    ESP_LOGI(TAG, "Starting download_image command...");

    esp_err_t ret = download_images_from_api();

    if (ret == ESP_OK) {
        printf("All images downloaded successfully!\n");
        return 0;
    } else {
        printf("Some errors occurred during download. Check logs for details.\n");
        return 1;
    }
}

// Public function to register command
int comp_download_image_func(int argc, char **argv)
{
    return download_image_cmd(argc, argv);
}
