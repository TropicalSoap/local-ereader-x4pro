#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

struct esp_http_client;
typedef esp_http_client* esp_http_client_handle_t;
typedef esp_err_t (*esp_crt_bundle_attach_fn)(void* conf);

struct esp_http_client_config_t {
  const char* url = nullptr;
  int buffer_size = 0;
  int buffer_size_tx = 0;
  int timeout_ms = 0;
  esp_crt_bundle_attach_fn crt_bundle_attach = nullptr;
  bool keep_alive_enable = false;
};

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* config);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char* key, const char* value);
esp_err_t esp_http_client_delete_header(esp_http_client_handle_t client, const char* key);
esp_err_t esp_http_client_get_url(esp_http_client_handle_t client, char* url, const int len);
esp_err_t esp_http_client_open(esp_http_client_handle_t client, int write_len);
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t client);
int esp_http_client_get_status_code(esp_http_client_handle_t client);
esp_err_t esp_http_client_set_redirection(esp_http_client_handle_t client);
esp_err_t esp_http_client_close(esp_http_client_handle_t client);
int esp_http_client_read(esp_http_client_handle_t client, char* buffer, int len);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t client);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client);
