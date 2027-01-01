/* Wi-Fi setup, updates and shared network startup. The M!X worker owns
 * its ESP-NOW station only during an active game connection. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/* Share the event loop with ESP-NOW without starting STA or a portal. */
esp_err_t wifi_peer_prepare(void);

typedef struct { char ssid[33]; int8_t rssi; bool secure; } wifi_ap_t;

extern bool g_wifi_wpa3_compat;                             /* WPA3 "Compatibility" routers: false = join them with WPA2 */
// Non-null only while joining Wi-Fi for an online room. Points at the menu's cancel flag.
extern const bool *g_wifi_online_cancel;
extern bool g_wifi_lean;                                    /* (2026-12-20) next wifi_on: 6 send buffers (radio inside a game) */
esp_err_t wifi_on(void);                                   /* start the Wi-Fi station (no connection yet) */
int wifi_scan(wifi_ap_t *out, int max);                    /* networks nearby, strongest first; -1 = error */
/* Connect and wait for an address. Returns ESP_OK, ESP_ERR_TIMEOUT, or ESP_FAIL (reason in *why: "WRONG PASSWORD",
 * "NETWORK NOT FOUND", ...) */
esp_err_t wifi_connect(const char *ssid, const char *pass, int timeout_ms, const char **why);
void wifi_off(void);
bool wifi_ip(char *buf, size_t n);                 /* "192.168.1.23" while connected */
int wifi_rssi(void);                                     /* signal of the last connection in dBm (0 = unknown) */                                       /* disconnect, stop, free the driver */

/* HTTPS GET into a buffer (text, zero-terminated). Follows redirects. */
esp_err_t net_get_text(const char *url, char *buf, size_t max);
esp_err_t net_get_text_quick(const char *url, char *buf, size_t max);   /* one try, no retries */
/* HTTPS GET into a file: downloaded into PSRAM first, then Wi-Fi is SWITCHED OFF and the file written (as
 * path.tmp, renamed when complete). progress(done, total) may be NULL; total is 0 if the server did not say.
 * Returns ESP_OK only for a complete file. Up to 3 tries. */
esp_err_t net_download(const char *url, const char *path, void (*progress)(long done, long total));

/* Exact time from internet time servers (SNTP), while connected. *utc = seconds since 1970 (UTC). Leaves the
 * ESP32's own clock set to UTC - the caller sets it back (TamaNest keeps it at local time for SD card file dates). */
#include <time.h>
esp_err_t net_get_utc(time_t *utc, int timeout_ms);

/* Phone setup (soft access point + setup page). portal_names: "TAMANEST-XXXX" + a new 8-digit password.
 * portal_start shows `nets` (from wifi_scan) on the page. portal_take: true once the phone sent a network
 * (copies it). portal_stop switches it all off. */
void portal_names(char *ssid, size_t ns, char *pass, size_t np);
void wifi_warmup(void);                     /* one start + stop at power-on (app_main): one-time pieces sit low */
void wifi_task_prepare(void);               /* call once in a task that will use the network (ui task) */
void portal_prepare(void);                   /* call before freeing memory for the access point */
esp_err_t portal_start(const char *ap_ssid, const char *ap_pass, const wifi_ap_t *nets, int n);
int portal_phones(void);
bool portal_take(char *ssid, size_t ns, char *pass, size_t np);
void portal_stop(void);
