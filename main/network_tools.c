/*
 * Network Tools - ifconfig
 */

#include <string.h>
#include "esp_log.h"
#include "esp_console.h"
#include "esp_netif.h"

int comp_ifconfig_func(int argc, char **argv)
{
    esp_netif_t *netif = NULL;
    esp_netif_ip_info_t ip_info;

    printf("Network Interface Configuration:\n");
    printf("=================================\n\n");

    // Get STA interface
    netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (netif) {
        if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
            printf("WiFi Station (STA):\n");
            printf("  IP Address : %d.%d.%d.%d\n",
                   IP2STR(&ip_info.ip));
            printf("  Netmask    : %d.%d.%d.%d\n",
                   IP2STR(&ip_info.netmask));
            printf("  Gateway    : %d.%d.%d.%d\n",
                   IP2STR(&ip_info.gw));

            // Get MAC address
            uint8_t mac[6];
            if (esp_netif_get_mac(netif, mac) == ESP_OK) {
                printf("  MAC Address: %02x:%02x:%02x:%02x:%02x:%02x\n",
                       mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            }
            printf("\n");
        }
    }

    // Get AP interface
    netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (netif) {
        if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
            printf("WiFi Access Point (AP):\n");
            printf("  IP Address : %d.%d.%d.%d\n",
                   IP2STR(&ip_info.ip));
            printf("  Netmask    : %d.%d.%d.%d\n",
                   IP2STR(&ip_info.netmask));
            printf("  Gateway    : %d.%d.%d.%d\n",
                   IP2STR(&ip_info.gw));

            // Get MAC address
            uint8_t mac[6];
            if (esp_netif_get_mac(netif, mac) == ESP_OK) {
                printf("  MAC Address: %02x:%02x:%02x:%02x:%02x:%02x\n",
                       mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            }
            printf("\n");
        }
    }

    return 0;
}
