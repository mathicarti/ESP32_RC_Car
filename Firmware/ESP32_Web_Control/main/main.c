#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "sdkconfig.h"

static const char *TAG = "CAR_WEB_SERVER";

#define AP_SSID "RC_Car"
#define AP_PASSWORD "12345678"
#define AP_CHANNEL 1
#define AP_MAX_CLIENTS 4

static const char *html = 
    "<!DOCTYPE html>"
    "<html>"
    "<head>"
    "<title>ESP-IDF: ESP32 Web Server</title>"
    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
    "</head>"
    "<body>"
    "<h1>ESP-IDF: ESP32 Web Server</h1>"
    "<p>Hello from ESP32!</p>"
    "</body>"
    "</html>";

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if (event_id == WIFI_EVENT_AP_STACONNECTED)
    {
        // event_data points to a struct describing the device that joined
        wifi_event_ap_staconnected_t *e = (wifi_event_ap_staconnected_t *)event_data;
        ESP_LOGI(TAG, "Device joined: " MACSTR ", AID=%d", MAC2STR(e->mac), e->aid);
    }
    else if (event_id == WIFI_EVENT_AP_STADISCONNECTED)
    {
        wifi_event_ap_stadisconnected_t *e = (wifi_event_ap_stadisconnected_t *)event_data;
        ESP_LOGI(TAG, "Device left: " MACSTR ", AID=%d", MAC2STR(e->mac), e->aid);
    }
}

// SoftAP init: creates ESP32 own WiFi network
static void init_wifi_softap(void)
{
    // Init the TCP/IP (lwIP) abstraction layer
    ESP_ERROR_CHECK(esp_netif_init());

    // Create the default event loop (the Wi-Fi driver posts events here)
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // Create the network interface for the AP.
    esp_netif_create_default_wifi_ap();

    // Init the WiFi driver
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Subscribe handler to WiFi events
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));

    wifi_config_t ap_config = {
        .ap = {
            .ssid           = AP_SSID,
            .ssid_len       = strlen(AP_SSID),
            .channel        = AP_CHANNEL,
            .password       = AP_PASSWORD,
            .max_connection = AP_MAX_CLIENTS,
            .authmode       = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg        = { .required = false },
        },
    };

    // Set WiFi, configure it and start it
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "SoftAP started. SSID: %s  Password: %s  Channel: %d", AP_SSID, AP_PASSWORD, AP_CHANNEL);
}

// HTTP handler for GET /
static esp_err_t hello_get_handler(httpd_req_t *req)
{
    // Tell the browser what kind of content this is (sets the Content-Type header)
    httpd_resp_set_type(req, "text/html");

    // Send the body. HTTPD_RESP_USE_STRLEN makes it call strlen() for us.
    // The server adds the "200 OK" status line by default.
    return httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
}


// Start the HTTP server and register our URI handlers
static httpd_handle_t start_webserver(void)
{
    // Defaults: port 80, a sensible stack size, max 8 URI handlers, etc.
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    httpd_handle_t server = NULL;

    // Creates the server task and starts listening on the port
    if (httpd_start(&server, &config) != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return NULL;
    }

    // Describe the route: "when a GET request arrives for '/', call hello_get_handler"
    httpd_uri_t hello_uri = {
        .uri      = "/",
        .method   = HTTP_GET,
        .handler  = hello_get_handler,
        .user_ctx = NULL,   // later: pass a queue handle here, read it via req->user_ctx
    };
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &hello_uri));

    ESP_LOGI(TAG, "HTTP server running on port %d", config.server_port);
    return server;
}

void app_main(void)
{
    // NVS: needed by the Wi-Fi driver (same as with ESP-NOW)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    init_wifi_softap();
    start_webserver();

    // Nothing else to do: the HTTP server and Wi-Fi run in their own tasks.
    // app_main may simply return; the server keeps running.
}