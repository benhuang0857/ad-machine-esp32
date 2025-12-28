/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#pragma once

/*------------------------------------------------------------*/
/* Macros */
#define PROMPT_STR CONFIG_IDF_TARGET
#define TASK_PRIO_3         3
#define TASK_PRIO_2         2
#define COMP_LOOP_PERIOD    5000
#define SEM_CREATE_ERR_STR                "semaphore creation failed"
#define QUEUE_CREATE_ERR_STR              "queue creation failed"

int comp_wifi_connect_func(int argc, char **argv);
int comp_wifi_scan_func(int argc, char **argv);
int comp_wifi_status_func(int argc, char **argv);
esp_err_t wifi_connect_auto(void);
int comp_wifi_reset_func(int argc, char **argv);
int comp_sdcard_init_func(int argc, char **argv);
int comp_sdcard_deinit_func(int argc, char **argv);
int comp_sdcard_write_func(int argc, char **argv);
int comp_sdcard_read_func(int argc, char **argv);
int comp_sdcard_test_func(int argc, char **argv);
int comp_sdcard_format_func(int argc, char **argv);
void sdcard_set_spi_bus_initialized(bool initialized);

int comp_ifconfig_func(int argc, char **argv);
int comp_download_image_func(int argc, char **argv);
