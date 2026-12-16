#pragma once
#include <stdint.h>
typedef int esp_err_t; struct esp_now_peer_info_t { uint8_t peer_addr[6]; uint8_t channel; bool encrypt; int ifidx; };
#define ESP_OK 0
#define ESP_IF_WIFI_STA 0
#define WIFI_IF_STA 0
struct esp_now_recv_info_t { uint8_t* src_addr; };
typedef enum { ESP_NOW_SEND_SUCCESS = 0, ESP_NOW_SEND_FAIL } esp_now_send_status_t;
esp_err_t esp_now_init(); esp_err_t esp_now_send(const uint8_t*, const uint8_t*, size_t);
