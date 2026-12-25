#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_lcd_types.h"
/* TamaNest: the 1.54-inch board shows TamaNest's 480 x 480 screen on its 240 x 240 panel (each 2 x 2 block averaged,
 * see esp32_s3_touch_lcd_1_54.c), so the rest of TamaNest draws exactly as on the AMOLED board. */
#define ESP_LCD_COLOR_FORMAT_RGB565    (1)
#define ESP_LCD_COLOR_FORMAT_RGB888    (2)
#define BSP_LCD_COLOR_FORMAT        (ESP_LCD_COLOR_FORMAT_RGB565)
#define BSP_LCD_BIGENDIAN           (1)
#define BSP_LCD_BITS_PER_PIXEL      (16)
#define BSP_LCD_COLOR_SPACE         (LCD_RGB_ELEMENT_ORDER_RGB)
#define BSP_LCD_H_RES              (480)    /* the screen TamaNest draws */
#define BSP_LCD_V_RES              (480)
#define BSP_LCD_PHYS_H_RES         (240)    /* the panel */
#define BSP_LCD_PHYS_V_RES         (240)
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int max_transfer_sz;
} bsp_display_config_t;
typedef enum {
    BSP_DISPLAY_ROTATE_0   = 0,
    BSP_DISPLAY_ROTATE_90  = 1,
    BSP_DISPLAY_ROTATE_180 = 2,
    BSP_DISPLAY_ROTATE_270 = 3,
} bsp_display_rotation_t;
esp_err_t bsp_display_new(const bsp_display_config_t *config, esp_lcd_panel_handle_t *ret_panel, esp_lcd_panel_io_handle_t *ret_io);
esp_err_t bsp_display_brightness_init(void);
esp_err_t bsp_display_rotation_set(bsp_display_rotation_t rotation);
/* Synchronous 240x240 host-order RGB565. Half-open bounds, even widths. */
typedef struct { uint8_t x0, y0, x1, y1; } bsp_lcd_rect_t;
bool bsp_lcd_present_native(const uint16_t *frame, const bsp_lcd_rect_t *areas, unsigned count);
/* Synchronous producer for physical strips. Fill all width*height pixels
 * in panel byte order. The driver owns the buffer and the display lock. */
typedef void (*bsp_lcd_strip_fn)(const void *ctx, uint16_t *out, int x, int y, int width, int height);
bool bsp_lcd_present_strips(const bsp_lcd_rect_t *areas, unsigned count, bsp_lcd_strip_fn fill, const void *ctx);
esp_err_t bsp_display_brightness_set(int brightness_percent);
int bsp_display_brightness_get(void);
esp_err_t bsp_display_backlight_on(void);
esp_err_t bsp_display_backlight_off(void);
#ifdef __cplusplus
}
#endif
