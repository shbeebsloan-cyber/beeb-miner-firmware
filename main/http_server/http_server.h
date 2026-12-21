#ifndef HTTP_SERVER_H_
#define HTTP_SERVER_H_

#include <esp_http_server.h>

#include "cJSON.h"

esp_err_t is_network_allowed(httpd_req_t * req);
esp_err_t set_cors_headers(httpd_req_t * req);
esp_err_t start_rest_server(void *pvParameters);
esp_err_t HTTP_send_json(httpd_req_t * req, const cJSON * item, int * prebuffer_len);

/** Checks settings from a JSON object and saves them if every one is valid. */
bool check_settings_and_update(const cJSON * const root, char ** redirect_url);

#endif /* HTTP_SERVER_H_ */
