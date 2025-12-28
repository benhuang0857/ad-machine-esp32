#include <string.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/spi_common.h"
#include "driver/sdspi_host.h"
#include "esp_log.h"
#include "esp_console.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "tinyusb.h"
#include "tusb_msc_storage.h"

static const char *TAG = "sdcard_example";

// SPI SD Card configuration for ESP32-S3
#define PIN_NUM_MISO GPIO_NUM_11
#define PIN_NUM_MOSI GPIO_NUM_9
#define PIN_NUM_CLK  GPIO_NUM_12
#define PIN_NUM_CS   GPIO_NUM_10

static sdmmc_card_t *card = NULL;
static bool sdcard_mounted = false;
static bool usb_msc_initialized = false;
static bool spi_bus_initialized = false;  // Track if SPI bus is already initialized

// MSC event callbacks
static void msc_mount_changed_cb(tinyusb_msc_event_t *event)
{
    if (event == NULL) {
        ESP_LOGW(TAG, "MSC event is NULL");
        return;
    }
    
    ESP_LOGI(TAG, "MSC mount changed: %s", event->mount_changed_data.is_mounted ? "mounted" : "unmounted");
}

static void msc_premount_changed_cb(tinyusb_msc_event_t *event)
{
    if (event == NULL) {
        ESP_LOGW(TAG, "MSC premount event is NULL");
        return;
    }
    
    ESP_LOGI(TAG, "MSC premount changed: %s", event->mount_changed_data.is_mounted ? "will mount" : "will unmount");
}

static esp_err_t init_sdcard(void)
{
    esp_err_t ret;

    // Options for mounting the filesystem.
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 32 * 1024
    };

    ESP_LOGI(TAG, "Initializing SD card");

    // Use settings defined above to initialize SD card and mount FAT filesystem.
    // Note: esp_vfs_fat_sdmmc/sdspi_mount is all-in-one convenience functions.
    // Please check its source code and implement error recovery when developing
    // production applications.

    ESP_LOGI(TAG, "Using SPI peripheral");

    // By default, SD card frequency is initialized to SDMMC_FREQ_DEFAULT (20MHz)
    // For setting a specific frequency, use host.max_freq_khz (range 400kHz - 20MHz for SDSPI)
    // Example: for fixed frequency of 10MHz, use host.max_freq_khz = 10000;
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    // host.max_freq_khz = 1000;
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = PIN_NUM_MISO,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };

    // Only initialize SPI bus if it hasn't been initialized yet
    if (!spi_bus_initialized) {
        ret = spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize bus.");
            return ret;
        }
        spi_bus_initialized = true;
        ESP_LOGI(TAG, "SPI bus initialized");
    } else {
        ESP_LOGI(TAG, "SPI bus already initialized, skipping initialization");
    }

    // This initializes the slot without card detect (CD) and write protect (WP) signals.
    // Modify slot_config.gpio_cd and slot_config.gpio_wp if your board has these signals.
    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    ESP_LOGI(TAG, "Mounting filesystem");
    ret = esp_vfs_fat_sdspi_mount("/sdcard", &host, &slot_config, &mount_config, &card);

    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount filesystem. "
                "If you want the card to be formatted, set format_if_mount_failed = true.");
        } else {
            ESP_LOGE(TAG, "Failed to initialize the card (%s). "
                "Make sure SD card lines have pull-up resistors in place.", esp_err_to_name(ret));
        }
        return ret;
    }
    ESP_LOGI(TAG, "Filesystem mounted");

    // Card has been initialized, print its properties
    sdmmc_card_print_info(stdout, card);
    sdcard_mounted = true;

    return ESP_OK;
}

static esp_err_t deinit_sdcard(void)
{
    if (!sdcard_mounted) {
        ESP_LOGE(TAG, "SD card not mounted");
        return ESP_ERR_INVALID_STATE;
    }

    // All done, unmount partition and disable SDMMC peripheral
    esp_vfs_fat_sdcard_unmount("/sdcard", card);
    ESP_LOGI(TAG, "Card unmounted");

    //deinitialize the bus after all devices are removed
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    spi_bus_free(host.slot);
    sdcard_mounted = false;
    spi_bus_initialized = false;  // Reset flag so SPI can be initialized again

    return ESP_OK;
}

static esp_err_t write_file(const char* path, const char* data)
{
    if (!sdcard_mounted) {
        ESP_LOGE(TAG, "SD card not mounted");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Opening file %s", path);
    FILE* f = fopen(path, "w");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for writing");
        return ESP_FAIL;
    }
    fprintf(f, "%s", data);
    fclose(f);
    ESP_LOGI(TAG, "File written");

    return ESP_OK;
}

static esp_err_t read_file(const char* path)
{
    if (!sdcard_mounted) {
        ESP_LOGE(TAG, "SD card not mounted");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Reading file %s", path);
    FILE* f = fopen(path, "r");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for reading");
        return ESP_FAIL;
    }

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        // strip newline
        char* pos = strchr(line, '\n');
        if (pos) {
            *pos = '\0';
        }
        ESP_LOGI(TAG, "Read from file: '%s'", line);
    }
    fclose(f);

    return ESP_OK;
}

static esp_err_t format_sdcard(void)
{
    esp_err_t ret;

    ESP_LOGI(TAG, "Formatting SD card to FAT32...");
    ESP_LOGW(TAG, "This will ERASE ALL DATA on the SD card!");

    // Initialize SPI bus first
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = PIN_NUM_MISO,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };

    ret = spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Failed to initialize bus.");
        return ret;
    }

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    // Mount with format enabled
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = true,  // Enable formatting
        .max_files = 5,
        .allocation_unit_size = 32 * 1024
    };

    ret = esp_vfs_fat_sdspi_mount("/sdcard", &host, &slot_config, &mount_config, &card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to format SD card: %s", esp_err_to_name(ret));
        spi_bus_free(host.slot);
        return ret;
    }

    ESP_LOGI(TAG, "SD card formatted successfully to FAT32");
    sdmmc_card_print_info(stdout, card);
    
    // Unmount after formatting
    esp_vfs_fat_sdcard_unmount("/sdcard", card);
    spi_bus_free(host.slot);
    card = NULL;
    sdcard_mounted = false;

    ESP_LOGI(TAG, "Format completed. Use 'sdcard_init' to remount.");
    return ESP_OK;
}

static int sdcard_init_cmd(int argc, char **argv)
{
    esp_err_t ret = init_sdcard();
    if (ret == ESP_OK) {
        printf("SD card initialized successfully\n");
    } else {
        printf("Failed to initialize SD card: %s\n", esp_err_to_name(ret));
    }
    return 0;
}

static int sdcard_deinit_cmd(int argc, char **argv)
{
    esp_err_t ret = deinit_sdcard();
    if (ret == ESP_OK) {
        printf("SD card deinitialized successfully\n");
    } else {
        printf("Failed to deinitialize SD card: %s\n", esp_err_to_name(ret));
    }
    return 0;
}

static int sdcard_write_cmd(int argc, char **argv)
{
    if (argc < 3) {
        printf("Usage: sdcard_write <filename> <data>\n");
        return 1;
    }

    char filepath[256];
    snprintf(filepath, sizeof(filepath), "/sdcard/%s", argv[1]);
    
    esp_err_t ret = write_file(filepath, argv[2]);
    if (ret == ESP_OK) {
        printf("File written successfully\n");
    } else {
        printf("Failed to write file: %s\n", esp_err_to_name(ret));
    }
    return 0;
}

static int sdcard_read_cmd(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: sdcard_read <filename>\n");
        return 1;
    }

    char filepath[256];
    snprintf(filepath, sizeof(filepath), "/sdcard/%s", argv[1]);
    
    esp_err_t ret = read_file(filepath);
    if (ret != ESP_OK) {
        printf("Failed to read file: %s\n", esp_err_to_name(ret));
    }
    return 0;
}

static int sdcard_test_cmd(int argc, char **argv)
{
    if (!sdcard_mounted) {
        printf("SD card not mounted. Please run 'sdcard_init' first.\n");
        return 1;
    }

    const char* test_data = "Hello ESP32 SD Card!\nThis is a test file.\nLine 3 data.";
    const char* test_file = "/sdcard/test.txt";

    printf("Testing SD card write/read operations...\n");

    // Write test
    esp_err_t ret = write_file(test_file, test_data);
    if (ret != ESP_OK) {
        printf("Write test failed: %s\n", esp_err_to_name(ret));
        return 1;
    }
    printf("Write test passed\n");

    // Read test
    ret = read_file(test_file);
    if (ret != ESP_OK) {
        printf("Read test failed: %s\n", esp_err_to_name(ret));
        return 1;
    }
    printf("Read test passed\n");

    printf("SD card test completed successfully!\n");
    return 0;
}

static int sdcard_format_cmd(int argc, char **argv)
{
    char confirm[10];
    printf("WARNING: This will ERASE ALL DATA on the SD card!\n");
    printf("Are you sure you want to format the SD card? (yes/no): ");
    
    // Simple confirmation check
    if (argc > 1 && strcmp(argv[1], "yes") == 0) {
        esp_err_t ret = format_sdcard();
        if (ret == ESP_OK) {
            printf("SD card formatted successfully to FAT32\n");
        } else {
            printf("Failed to format SD card: %s\n", esp_err_to_name(ret));
        }
    } else {
        printf("Format cancelled. Use 'sdcard_format yes' to confirm formatting.\n");
    }
    
    return 0;
}

int comp_sdcard_init_func(int argc, char **argv)
{
    return sdcard_init_cmd(argc, argv);
}

int comp_sdcard_deinit_func(int argc, char **argv)
{
    return sdcard_deinit_cmd(argc, argv);
}

int comp_sdcard_write_func(int argc, char **argv)
{
    return sdcard_write_cmd(argc, argv);
}

int comp_sdcard_read_func(int argc, char **argv)
{
    return sdcard_read_cmd(argc, argv);
}

int comp_sdcard_test_func(int argc, char **argv)
{
    return sdcard_test_cmd(argc, argv);
}

int comp_sdcard_format_func(int argc, char **argv)
{
    return sdcard_format_cmd(argc, argv);
}

static esp_err_t init_sdcard_for_usb(void)
{
    esp_err_t ret;

    ESP_LOGI(TAG, "Initializing SD card for USB MSC");

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = PIN_NUM_MISO,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };

    // Only initialize SPI bus if it hasn't been initialized yet
    if (!spi_bus_initialized) {
        ret = spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize bus.");
            return ret;
        }
        spi_bus_initialized = true;
        ESP_LOGI(TAG, "SPI bus initialized");
    } else {
        ESP_LOGI(TAG, "SPI bus already initialized, skipping initialization");
    }

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 32 * 1024
    };

    // Initialize SD card - use temporary mount path
    const char *temp_mount_path = "/sdcard_temp";
    ret = esp_vfs_fat_sdspi_mount(temp_mount_path, &host, &slot_config, &mount_config, &card);
    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount filesystem. If you want the card to be formatted, set format_if_mount_failed = true.");
        } else {
            ESP_LOGE(TAG, "Failed to initialize the card (%s). Make sure SD card lines have pull-up resistors in place.", esp_err_to_name(ret));
        }
        return ret;
    }

    // Unmount from VFS so it can be used by USB MSC
    esp_vfs_fat_sdcard_unmount(temp_mount_path, card);
    
    ESP_LOGI(TAG, "SD card initialized successfully");
    ESP_LOGI(TAG, "Card size: %llu MB", ((uint64_t) card->csd.capacity) * card->csd.sector_size / (1024 * 1024));
    
    return ESP_OK;
}

static esp_err_t init_usb_msc_device(void)
{
    if (usb_msc_initialized) {
        ESP_LOGI(TAG, "USB MSC already initialized");
        return ESP_OK;
    }

    // Initialize SD card for USB MSC
    esp_err_t ret = init_sdcard_for_usb();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize SD card for USB MSC");
        return ret;
    }
    
    // Initialize TinyUSB
    ESP_LOGI(TAG, "USB initialization");
    const tinyusb_config_t tusb_cfg = {
        .device_descriptor = NULL,
        .string_descriptor = NULL,
        .string_descriptor_count = 0,
        .external_phy = false,
        .configuration_descriptor = NULL,
    };
    
    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));
    
    // Configure MSC with SD card
    const esp_vfs_fat_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 32 * 1024
    };
    
    const tinyusb_msc_sdmmc_config_t msc_cfg = {
        .card = card,
        .callback_mount_changed = msc_mount_changed_cb,
        .callback_premount_changed = msc_premount_changed_cb,
        .mount_config = mount_config,
    };
    
    ESP_ERROR_CHECK(tinyusb_msc_storage_init_sdmmc(&msc_cfg));
    
    usb_msc_initialized = true;
    ESP_LOGI(TAG, "USB MSC initialized successfully with SD card storage");
    ESP_LOGI(TAG, "Device should now appear as a USB drive on your computer");
    ESP_LOGI(TAG, "You can now transfer files to/from the SD card via USB");
    
    return ESP_OK;
}

esp_err_t init_sdcard_auto(void)
{
    return init_sdcard();
}

esp_err_t init_usb_msc_auto(void)
{
    return init_usb_msc_device();
}

void sdcard_set_spi_bus_initialized(bool initialized)
{
    spi_bus_initialized = initialized;
}