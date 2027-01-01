// Finds, checks and downloads the latest release exactly as a display does, but doesn't restart into it.
#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "store.h"
#include "update.h"
#include <stdio.h>

static void run(void *arg)
{
    (void)arg;
    upd_t r = UPD_WAIT;
    for (int i = 0; i < 3 && r != UPD_READY; i++) { // also gets past a passing network problem
        update_in_t in = {.online = true, .enabled = true, .quiet = false, .local_min = 600, .local_day = 1};
        r = update_tick(&in);
        printf("LIVE try %d: state %d %s\n", i + 1, r, update_why());
        if (r != UPD_READY) vTaskDelay(pdMS_TO_TICKS(121000));
    }
    printf(r == UPD_READY ? "LIVE PASSED\n" : "LIVE FAILED\n");
    vTaskDelete(NULL);
}
void app_main(void)
{
    store_init();
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_config_t nc = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *n = esp_netif_new(&nc);
    eth_mac_config_t mc = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t pc = ETH_PHY_DEFAULT_CONFIG();
    pc.autonego_timeout_ms = 100;
    esp_eth_config_t ec = ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mc), esp_eth_phy_new_dp83848(&pc));
    esp_eth_handle_t h;
    ESP_ERROR_CHECK(esp_eth_driver_install(&ec, &h));
    esp_netif_attach(n, esp_eth_new_netif_glue(h));
    esp_eth_start(h);
    vTaskDelay(pdMS_TO_TICKS(5000));
#ifdef LIVE_DNS
    esp_netif_dns_info_t d = {.ip.type = ESP_IPADDR_TYPE_V4};
    d.ip.u_addr.ip4.addr = esp_ip4addr_aton(LIVE_DNS);
    esp_netif_set_dns_info(n, ESP_NETIF_DNS_MAIN, &d);
#endif
    update_start();
    xTaskCreatePinnedToCore(run, "net", 14336, NULL, 3, NULL, 0); // same stack as on a display
}
