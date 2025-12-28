/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#include <string.h>
#include <sys/unistd.h>
#include <dirent.h>
#include <errno.h>
#include "esp_console.h"
#include "basic_freertos_smp_usage.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_check.h"
#include "sdmmc_cmd.h"
#include "driver/spi_common.h"
#include "driver/sdspi_host.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tinyusb.h"
#include "tusb_msc_storage.h"

#define PIN_NUM_MISO 11
#define PIN_NUM_MOSI 9
#define PIN_NUM_CLK  12
#define PIN_NUM_CS   10

#define BASE_PATH "/data"

// USB MSC descriptor definitions
enum {
    ITF_NUM_MSC = 0,
    ITF_NUM_TOTAL
};

enum {
    EDPT_MSC_OUT = 0x01,
    EDPT_MSC_IN  = 0x81
};

#define TUSB_DESC_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN)

static char const *string_desc_arr[] = {
    (const char[]) { 0x09, 0x04 },  // 0: is supported language is English (0x0409)
    "TinyUSB",                      // 1: Manufacturer
    "TinyUSB Device",               // 2: Product
    "123456",                       // 3: Serials
    "Example MSC",                  // 4. MSC
};
/*********************************************************************** TinyUSB descriptors*/

static tusb_desc_device_t descriptor_config = {
    .bLength = sizeof(descriptor_config),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x303A, // This is Espressif VID. This needs to be changed according to Users / Customers
    .idProduct = 0x4002,
    .bcdDevice = 0x100,
    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,
    .bNumConfigurations = 0x01
};

static uint8_t const msc_fs_configuration_desc[] = {
    // Config number, interface count, string index, total length, attribute, power in mA
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, TUSB_DESC_TOTAL_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),

    // Interface number, string index, EP Out & EP In address, EP size
    TUD_MSC_DESCRIPTOR(ITF_NUM_MSC, 0, EDPT_MSC_OUT, EDPT_MSC_IN, 64),
};

static const char *TAG = "main";

static SemaphoreHandle_t _wait_console_smp = NULL;

// Forward declarations for initialization functions
extern esp_err_t init_sdcard_auto(void);
extern esp_err_t init_usb_msc_auto(void);

static void register_wifi_commands(void)
{
    const esp_console_cmd_t wifi_connect_cmd = {
        .command = "wifi_connect",
        .help = "Connect to WiFi network: wifi_connect <ssid> <password>",
        .hint = NULL,
        .func = &comp_wifi_connect_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&wifi_connect_cmd));

    const esp_console_cmd_t wifi_scan_cmd = {
        .command = "wifi_scan",
        .help = "Scan for available WiFi networks",
        .hint = NULL,
        .func = &comp_wifi_scan_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&wifi_scan_cmd));

    const esp_console_cmd_t wifi_status_cmd = {
        .command = "wifi_status",
        .help = "Show WiFi connection status",
        .hint = NULL,
        .func = &comp_wifi_status_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&wifi_status_cmd));

    const esp_console_cmd_t wifi_reset_cmd = {
        .command = "wifi_reset",
        .help = "Clear saved WiFi credentials (restart required)",
        .hint = NULL,
        .func = &comp_wifi_reset_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&wifi_reset_cmd));
}

static void register_sdcard_commands(void)
{
    const esp_console_cmd_t sdcard_init_cmd = {
        .command = "sdcard_init",
        .help = "Initialize SD card with SPI interface",
        .hint = NULL,
        .func = &comp_sdcard_init_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&sdcard_init_cmd));

    const esp_console_cmd_t sdcard_deinit_cmd = {
        .command = "sdcard_deinit",
        .help = "Deinitialize SD card",
        .hint = NULL,
        .func = &comp_sdcard_deinit_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&sdcard_deinit_cmd));

    const esp_console_cmd_t sdcard_write_cmd = {
        .command = "sdcard_write",
        .help = "Write data to SD card file: sdcard_write <filename> <data>",
        .hint = NULL,
        .func = &comp_sdcard_write_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&sdcard_write_cmd));

    const esp_console_cmd_t sdcard_read_cmd = {
        .command = "sdcard_read",
        .help = "Read data from SD card file: sdcard_read <filename>",
        .hint = NULL,
        .func = &comp_sdcard_read_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&sdcard_read_cmd));

    const esp_console_cmd_t sdcard_test_cmd = {
        .command = "sdcard_test",
        .help = "Test SD card read/write operations",
        .hint = NULL,
        .func = &comp_sdcard_test_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&sdcard_test_cmd));

    const esp_console_cmd_t sdcard_format_cmd = {
        .command = "sdcard_format",
        .help = "Format SD card to FAT32: sdcard_format yes",
        .hint = NULL,
        .func = &comp_sdcard_format_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&sdcard_format_cmd));
}

static void register_network_commands(void)
{
    const esp_console_cmd_t ifconfig_cmd = {
        .command = "ifconfig",
        .help = "Show network interface configuration",
        .hint = NULL,
        .func = &comp_ifconfig_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&ifconfig_cmd));
}

static void register_usb_commands(void)
{
}

static void register_download_commands(void)
{
    const esp_console_cmd_t download_image_cmd = {
        .command = "download_image",
        .help = "Download advertisement images from API to SD card",
        .hint = NULL,
        .func = &comp_download_image_func,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&download_image_cmd));
}

static void _mount(void)
{
    ESP_LOGI(TAG, "Mount storage...");
    ESP_ERROR_CHECK(tinyusb_msc_storage_mount(BASE_PATH));

    // List all the files in this directory
    ESP_LOGI(TAG, "\nls command output:");
    struct dirent *d;
    DIR *dh = opendir(BASE_PATH);
    if (!dh) {
        if (errno == ENOENT) {
            //If the directory is not found
            ESP_LOGE(TAG, "Directory doesn't exist %s", BASE_PATH);
        } else {
            //If the directory is not readable then throw error and exit
            ESP_LOGE(TAG, "Unable to read directory %s", BASE_PATH);
        }
        return;
    }
    //While the next entry is not readable we will print directory files
    while ((d = readdir(dh)) != NULL) {
        printf("%s\n", d->d_name);
    }
    closedir(dh);
}

static void config_console(void)
{
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    /* Prompt to be printed before each line.
     * This can be customized, made dynamic, etc.
     */
    repl_config.prompt = PROMPT_STR ">";
    repl_config.max_cmdline_length = 1024;
    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&uart_config, &repl_config, &repl));

    esp_console_register_help_command();

    // register entry functions for each component
    register_wifi_commands();
    register_sdcard_commands();
    register_network_commands();
    register_usb_commands();
    register_download_commands();

    ESP_ERROR_CHECK(esp_console_start_repl(repl));
    printf("\n"
           "Please type the component you would like to run.\n");
}

static void storage_mount_changed_cb(tinyusb_msc_event_t *event)
{
    ESP_LOGI(TAG, "Storage mounted to application: %s", event->mount_changed_data.is_mounted ? "Yes" : "No");
}

static esp_err_t storage_init_sdmmc(sdmmc_card_t **card)
{
    esp_err_t ret = ESP_OK;
    bool host_init = false;
    sdmmc_card_t *sd_card;

    ESP_LOGI(TAG, "Initializing SPI SD Card");

    // Use SPI host for SD card instead of SDMMC
    // SPI frequency can be configured from 400kHz to 40MHz
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();

    // SPI bus configuration for SD card
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = PIN_NUM_MISO,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };
    ret = spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize SPI bus");
        return ret;
    }

    // Mark SPI bus as initialized so sdcard_init command won't try to initialize it again
    sdcard_set_spi_bus_initialized(true);

    // SPI device configuration for SD card
    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    // not using ff_memalloc here, as allocation in internal RAM is preferred
    sd_card = (sdmmc_card_t *)malloc(sizeof(sdmmc_card_t));
    ESP_GOTO_ON_FALSE(sd_card, ESP_ERR_NO_MEM, clean, TAG, "could not allocate new sdmmc_card_t");

    ESP_GOTO_ON_ERROR((*host.init)(), clean, TAG, "Host Config Init fail");
    host_init = true;

    ESP_GOTO_ON_ERROR(sdspi_host_init_device(&slot_config, &host.slot),
                      clean, TAG, "Host init slot fail");

    while (sdmmc_card_init(&host, sd_card)) {
        ESP_LOGE(TAG, "The detection pin of the slot is disconnected(Insert uSD card). Retrying...");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }

    // Card has been initialized, print its properties
    sdmmc_card_print_info(stdout, sd_card);
    *card = sd_card;

    return ESP_OK;

clean:
    if (host_init) {
        if (host.flags & SDMMC_HOST_FLAG_DEINIT_ARG) {
            host.deinit_p(host.slot);
        } else {
            (*host.deinit)();
        }
        spi_bus_free(host.slot);
    }
    if (sd_card) {
        free(sd_card);
        sd_card = NULL;
    }
    return ret;
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting automatic storage initialization...");

    _wait_console_smp = xSemaphoreCreateBinary();
    if (_wait_console_smp == NULL) {
        ESP_LOGE(TAG, "Failed to create semaphore for console");
        return;
    }

    static sdmmc_card_t *card = NULL;
    ESP_ERROR_CHECK(storage_init_sdmmc(&card));

    const tinyusb_msc_sdmmc_config_t config_sdmmc = {
        .card = card,
        .callback_mount_changed = storage_mount_changed_cb,  /* First way to register the callback. This is while initializing the storage. */
        .mount_config.max_files = 5,
    };
    ESP_ERROR_CHECK(tinyusb_msc_storage_init_sdmmc(&config_sdmmc));
    ESP_ERROR_CHECK(tinyusb_msc_register_callback(TINYUSB_MSC_EVENT_MOUNT_CHANGED, storage_mount_changed_cb)); /* Other way to register the callback i.e. registering using separate API. If the callback had been already registered, it will be overwritten. */

    //mounted in the app by default
    _mount();

    ESP_LOGI(TAG, "USB MSC initialization");
    const tinyusb_config_t tusb_cfg = {
        .device_descriptor = &descriptor_config,
        .string_descriptor = string_desc_arr,
        .string_descriptor_count = sizeof(string_desc_arr) / sizeof(string_desc_arr[0]),
        .external_phy = false,
        .configuration_descriptor = msc_fs_configuration_desc,
    };
    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));
    ESP_LOGI(TAG, "USB MSC initialization DONE");

    // Auto-connect to WiFi on startup
    ESP_LOGI(TAG, "Starting WiFi auto-connect...");
    wifi_connect_auto();

    // Start console for additional commands
    config_console();
}
