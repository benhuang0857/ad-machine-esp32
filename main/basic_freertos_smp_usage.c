/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */

#include "esp_console.h"
#include "basic_freertos_smp_usage.h"
#include "sdkconfig.h"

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

    ESP_ERROR_CHECK(esp_console_start_repl(repl));
    printf("\n"
           "Please type the component you would like to run.\n");
}

void app_main(void)
{
    config_console();
}
