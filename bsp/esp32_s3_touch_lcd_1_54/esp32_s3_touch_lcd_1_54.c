#include "esp_timer.h"
/* TamaNest board support for the Waveshare ESP32-S3-Touch-LCD-1.54 (2026-12-04).
 * Pins and panel set-up from Waveshare's examples (github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54, 01_factory);
 * structure and the audio / SD parts follow TamaNest's AMOLED 2.16 board support (bsp/esp32_s3_touch_amoled_2_16).
 *
 * The display: TamaNest draws a 480 x 480 screen. This board's ST7789 panel is 240 x 240, so the board support
 * gives LVGL (and TamaNest's direct drawing) a VIRTUAL 480 x 480 panel: every drawn area is kept in a full-size copy
 * (PSRAM) and each 2 x 2 block of it is averaged into one panel pixel, sent over SPI in small strips. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdmmc_cmd.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io_interface.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_vfs_fat.h"
#include "esp_heap_caps.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_codec_dev_defaults.h"
#include "bsp/esp32_s3_touch_lcd_1_54.h"
#include "bsp_err_check.h"
#include "bsp/display.h"

static const char *TAG = "LCD-1.54";

static i2c_master_bus_handle_t i2c_handle = NULL;
static bool i2c_initialized = false;
sdmmc_card_t *bsp_sdcard = NULL;
static i2s_chan_handle_t i2s_tx_chan = NULL;
static const audio_codec_data_if_t *i2s_data_if = NULL;
static int s_brightness = 100;

/* ------------------------------------------------------------------------------------------------ power latch */
void bsp_power_latch(bool on)
{
    gpio_config_t io = { .pin_bit_mask = 1ULL << BSP_POWER_LATCH, .mode = GPIO_MODE_OUTPUT };
    if (on) { gpio_hold_dis(BSP_POWER_LATCH); gpio_config(&io); gpio_set_level(BSP_POWER_LATCH, 1); gpio_hold_en(BSP_POWER_LATCH); }
    else { gpio_hold_dis(BSP_POWER_LATCH); gpio_set_level(BSP_POWER_LATCH, 0); }
}

/* ------------------------------------------------------------------------------------------------ I2C */
esp_err_t bsp_i2c_init(void)
{
    if (i2c_initialized) return ESP_OK;
    i2c_master_bus_config_t conf = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .sda_io_num = BSP_I2C_SDA,
        .scl_io_num = BSP_I2C_SCL,
        .i2c_port = BSP_I2C_NUM,
        .flags.enable_internal_pullup = true,
    };
    BSP_ERROR_CHECK_RETURN_ERR(i2c_new_master_bus(&conf, &i2c_handle));
    i2c_initialized = true;
    return ESP_OK;
}
esp_err_t bsp_i2c_deinit(void)
{
    BSP_ERROR_CHECK_RETURN_ERR(i2c_del_master_bus(i2c_handle));
    i2c_initialized = false;
    return ESP_OK;
}
i2c_master_bus_handle_t bsp_i2c_get_handle(void) { bsp_i2c_init(); return i2c_handle; }

/* ------------------------------------------------------------------------------------------------ SD card (4-bit) */
static sdmmc_slot_config_t sd_slot(void)
{
    sdmmc_slot_config_t s = SDMMC_SLOT_CONFIG_DEFAULT();
    s.clk = BSP_SD_CLK; s.cmd = BSP_SD_CMD; s.d0 = BSP_SD_D0; s.d1 = BSP_SD_D1; s.d2 = BSP_SD_D2; s.d3 = BSP_SD_D3;
    s.d4 = GPIO_NUM_NC; s.d5 = GPIO_NUM_NC; s.d6 = GPIO_NUM_NC; s.d7 = GPIO_NUM_NC;
    s.cd = SDMMC_SLOT_NO_CD; s.wp = SDMMC_SLOT_NO_WP; s.width = 4; s.flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    return s;
}
esp_err_t bsp_sdcard_mount(void)
{
    const esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };
    const sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    const sdmmc_slot_config_t slot = sd_slot();
    return esp_vfs_fat_sdmmc_mount(BSP_SD_MOUNT_POINT, &host, &slot, &mount_config, &bsp_sdcard);
}
/* (as the AMOLED board support) the card without its file system, for USB DRIVE mode */
esp_err_t bsp_sdcard_init_raw(void)
{
    if (bsp_sdcard) return ESP_OK;
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    const sdmmc_slot_config_t slot = sd_slot();
    esp_err_t e = sdmmc_host_init();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return e;
    e = sdmmc_host_init_slot(host.slot, &slot);
    if (e != ESP_OK) return e;
    sdmmc_card_t *card = calloc(1, sizeof *card);
    if (!card) return ESP_ERR_NO_MEM;
    e = sdmmc_card_init(&host, card);
    if (e != ESP_OK) { free(card); return e; }
    bsp_sdcard = card;
    return ESP_OK;
}
esp_err_t bsp_sdcard_unmount(void) { return esp_vfs_fat_sdcard_unmount(BSP_SD_MOUNT_POINT, bsp_sdcard); }

/* ------------------------------------------------------------------------------------------------ audio (ES8311, speaker only) */
esp_err_t bsp_audio_init(const i2s_std_config_t *i2s_config)
{
    if (i2s_tx_chan) return ESP_OK;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(CONFIG_BSP_I2S_NUM, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;
    BSP_ERROR_CHECK_RETURN_ERR(i2s_new_channel(&chan_cfg, &i2s_tx_chan, NULL));
    const i2s_std_config_t def = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(22050),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = { .mclk = BSP_I2S_MCLK, .bclk = BSP_I2S_SCLK, .ws = BSP_I2S_LCLK, .dout = BSP_I2S_DOUT, .din = I2S_GPIO_UNUSED },
    };
    esp_err_t e = i2s_channel_init_std_mode(i2s_tx_chan, i2s_config ? i2s_config : &def);
    if (e == ESP_OK) e = i2s_channel_enable(i2s_tx_chan);
    if (e != ESP_OK) { i2s_del_channel(i2s_tx_chan); i2s_tx_chan = NULL; return e; }
    audio_codec_i2s_cfg_t i2s_cfg = { .port = CONFIG_BSP_I2S_NUM, .rx_handle = NULL, .tx_handle = i2s_tx_chan };
    i2s_data_if = audio_codec_new_i2s_data(&i2s_cfg);
    return i2s_data_if ? ESP_OK : ESP_FAIL;
}
esp_codec_dev_handle_t bsp_audio_codec_speaker_init(void)
{
    if (i2s_data_if == NULL) {
        BSP_ERROR_CHECK_RETURN_NULL(bsp_i2c_init());
        BSP_ERROR_CHECK_RETURN_NULL(bsp_audio_init(NULL));
    }
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    audio_codec_i2c_cfg_t i2c_cfg = { .port = BSP_I2C_NUM, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = i2c_handle };
    const audio_codec_ctrl_if_t *ctrl = audio_codec_new_i2c_ctrl(&i2c_cfg);
    BSP_NULL_CHECK(ctrl, NULL);
    es8311_codec_cfg_t cfg = {
        .ctrl_if = ctrl, .gpio_if = gpio_if, .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = BSP_POWER_AMP_IO, .pa_reverted = false, .master_mode = false, .use_mclk = true,
        .hw_gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 },
    };
    const audio_codec_if_t *dev = es8311_codec_new(&cfg);
    BSP_NULL_CHECK(dev, NULL);
    esp_codec_dev_cfg_t dc = { .dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = dev, .data_if = i2s_data_if };
    return esp_codec_dev_new(&dc);
}

/* ------------------------------------------------------------------------------------------------ backlight */
#define BL_TIMER   LEDC_TIMER_0
#define BL_MODE    LEDC_LOW_SPEED_MODE
#define BL_CH      LEDC_CHANNEL_0
esp_err_t bsp_display_brightness_init(void)
{
    ledc_timer_config_t t = { .speed_mode = BL_MODE, .timer_num = BL_TIMER, .duty_resolution = LEDC_TIMER_10_BIT,
                              .freq_hz = 5000, .clk_cfg = LEDC_USE_XTAL_CLK };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&t), TAG, "backlight timer");
    ledc_channel_config_t c = { .speed_mode = BL_MODE, .channel = BL_CH, .timer_sel = BL_TIMER, .intr_type = LEDC_INTR_DISABLE,
                                .gpio_num = BSP_LCD_BACKLIGHT, .duty = 0, .hpoint = 0 };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&c), TAG, "backlight channel");
    return bsp_display_brightness_set(0);   /* dark until TamaNest's first frame (the LCD keeps its old picture through a reset) */
}
esp_err_t bsp_display_brightness_set(int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    s_brightness = pct;
    /* a gentle curve: TamaNest's low settings (10-40 %) stay readable on this LCD */
    uint32_t duty = pct ? (uint32_t)(40 + pct * 983 / 100) : 0;
    /* (Rurounik R04, owner's request 2026-12-11) dimmer low settings: 10-30 % a third, 40-60 % half; 70-100 % unchanged */
    /* (2026-12-18: 5% steps - by range, so 5..30 % a third and 35..60 % half; stays in order) */
    if (pct <= 30) duty = (duty + 1u) / 3u;
    else if (pct <= 60) duty = (duty + 1u) / 2u;
    ledc_set_duty(BL_MODE, BL_CH, duty);
    return ledc_update_duty(BL_MODE, BL_CH);
}
int bsp_display_brightness_get(void) { return s_brightness; }
esp_err_t bsp_display_backlight_off(void) { return bsp_display_brightness_set(0); }
esp_err_t bsp_display_backlight_on(void) { return bsp_display_brightness_set(100); }

/* ------------------------------------------------------------------------------------------------ virtual 480 x 480 panel */
#define VW 480
#define PW 240
#define STRIP_ROWS 12
static esp_lcd_panel_handle_t s_real;         /* the ST7789 */
static esp_lcd_panel_io_handle_t s_real_io;
static uint16_t *s_shadow;                     /* 480 x 480, as LVGL / TamaNest send it (byte-swapped RGB565) */
static uint16_t *s_buf[2];                     /* DMA strips for the panel */
static SemaphoreHandle_t s_free;               /* strip buffers free (counting, 2) */
static SemaphoreHandle_t s_draw_mtx;
static volatile int s_pending;                 /* strips sent and not yet done */
static volatile bool s_notify;                 /* the virtual draw is complete once s_pending reaches 0 */
static esp_lcd_panel_io_color_trans_done_cb_t s_user_cb;
static void *s_user_ctx;
static struct esp_lcd_panel_io_t s_vio;
static struct esp_lcd_panel_t s_vpanel;
static int s_rot = BSP_DISPLAY_ROTATE_270;      /* current turn (TamaNest: 270 = normal way up) */

static bool IRAM_ATTR real_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *ed, void *ctx)
{
    BaseType_t hp = pdFALSE;
    bool r = false;
    xSemaphoreGiveFromISR(s_free, &hp);
    if (__atomic_sub_fetch(&s_pending, 1, __ATOMIC_SEQ_CST) == 0 && s_notify) {
        s_notify = false;
        if (s_user_cb) r = s_user_cb(&s_vio, ed, s_user_ctx);
    }
    return r || hp == pdTRUE;
}

static inline uint16_t avg4(uint16_t a, uint16_t b, uint16_t c, uint16_t d)
{
    a = __builtin_bswap16(a); b = __builtin_bswap16(b); c = __builtin_bswap16(c); d = __builtin_bswap16(d);
    uint32_t r = ((a >> 11) + (b >> 11) + (c >> 11) + (d >> 11) + 2) >> 2;
    uint32_t g = (((a >> 5) & 63) + ((b >> 5) & 63) + ((c >> 5) & 63) + ((d >> 5) & 63) + 2) >> 2;
    uint32_t bl = ((a & 31) + (b & 31) + (c & 31) + (d & 31) + 2) >> 2;
    return __builtin_bswap16((uint16_t)((r << 11) | (g << 5) | bl));
}

/* One SPI user at a time (2026-12-14): the 1.54 froze after waking from menu sleep - TamaNest's wake commands (a polling
 * transaction from the ui task) were on the bus while LVGL's flush queued a picture strip: "Cannot acquire bus when a
 * polling transaction is in progress", the strip was dropped, its "sent" callback never came and LVGL waited forever.
 * Every command and picture strip to the real panel now goes through s_io_mtx; a strip that still cannot be queued
 * is tried again, and if it never goes out LVGL is told it is done anyway (a missing strip, not a frozen screen). */
static SemaphoreHandle_t s_io_mtx;
static esp_err_t io_lock(void) { if (s_io_mtx) xSemaphoreTake(s_io_mtx, portMAX_DELAY); return ESP_OK; }
static void io_unlock(void) { if (s_io_mtx) xSemaphoreGive(s_io_mtx); }
static esp_err_t real_draw(int x0, int y0, int x1, int y1, const void *px)
{
    esp_err_t r = ESP_FAIL;
    for (int tries = 0; tries < 20 && r != ESP_OK; tries++) {
        if (tries) vTaskDelay(1);
        io_lock();
        r = esp_lcd_panel_draw_bitmap(s_real, x0, y0, x1, y1, px);
        io_unlock();
    }
    return r;
}
static void strip_lost(void)                    /* a strip that never went out: keep the count right, free its buffer */
{
    xSemaphoreGive(s_free);
    if (__atomic_sub_fetch(&s_pending, 1, __ATOMIC_SEQ_CST) == 0 && s_notify) {
        s_notify = false;
        esp_lcd_panel_io_event_data_t ed; memset(&ed, 0, sizeof ed);
        if (s_user_cb) s_user_cb(&s_vio, &ed, s_user_ctx);
    }
}
static esp_err_t vp_draw(esp_lcd_panel_t *p, int x0, int y0, int x1, int y1, const void *data)
{
    (void)p;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > VW) x1 = VW;
    if (y1 > VW) y1 = VW;
    if (x0 >= x1 || y0 >= y1) return ESP_OK;
    xSemaphoreTake(s_draw_mtx, portMAX_DELAY);
    const uint16_t *src = data;
    const int w = x1 - x0;
    for (int y = y0; y < y1; y++) memcpy(s_shadow + y * VW + x0, src + (y - y0) * w, (size_t)w * 2);
    const int dx0 = x0 / 2, dx1 = (x1 + 1) / 2, dy0 = y0 / 2, dy1 = (y1 + 1) / 2, dw = dx1 - dx0;
    int k = 0;
    for (int dy = dy0; dy < dy1; dy += STRIP_ROWS) {
        int n = dy1 - dy < STRIP_ROWS ? dy1 - dy : STRIP_ROWS;
        xSemaphoreTake(s_free, portMAX_DELAY);
        uint16_t *o = s_buf[k]; k ^= 1;
        for (int r = 0; r < n; r++) {
            const uint16_t *a = s_shadow + (dy + r) * 2 * VW + dx0 * 2, *b = a + VW;
            uint16_t *q = o + r * dw;
            for (int x = 0; x < dw; x++, a += 2, b += 2) q[x] = avg4(a[0], a[1], b[0], b[1]);   /* (averaging: the owner preferred it to taking every other pixel, 2026-12-05) */
        }
        __atomic_add_fetch(&s_pending, 1, __ATOMIC_SEQ_CST);
        if (dy + n >= dy1) s_notify = true;           /* the last strip: tell LVGL when it is out */
        if (real_draw(dx0, dy, dx1, dy + n, o) != ESP_OK) strip_lost();
    }
    xSemaphoreGive(s_draw_mtx);
    return ESP_OK;
}
/* Frame14/Sprite16: a synchronous gameplay transaction. The existing
 * shadow is the staging buffer, not a new framebuffer. Drain the original
 * DMA queue before borrowing it; leave normal LVGL callbacks unchanged. */
static void r02_dma_drain(void)
{
    xSemaphoreTake(s_free, portMAX_DELAY);
    xSemaphoreTake(s_free, portMAX_DELAY);
    while (__atomic_load_n(&s_pending, __ATOMIC_SEQ_CST) != 0) vTaskDelay(1);
    xSemaphoreGive(s_free);
    xSemaphoreGive(s_free);
}
void bsp_r02_frame_begin(void)
{
    xSemaphoreTake(s_draw_mtx, portMAX_DELAY);
    r02_dma_drain();
}
void bsp_r02_frame_stage(int x0,int y0,int x1,int y1,const uint16_t *src)
{
    const int w = x1-x0;
    for (int y=y0;y<y1;y++) memcpy(s_shadow+y*VW+x0,src+(y-y0)*w,(size_t)w*2);
}
bool bsp_r02_frame_end(int x0,int y0,int x1,int y1,bool native_pixels)
{
    const int dx0=x0/2, dx1=(x1+1)/2, dy0=y0/2, dy1=(y1+1)/2, dw=dx1-dx0;
    if (dw <= 0 || dy1 <= dy0) { xSemaphoreGive(s_draw_mtx); return true; }
    const int strip_rows = ((PW*STRIP_ROWS)/dw)&~1;
    native_pixels = native_pixels && !((x0|x1|y0|y1)&1);
    bool ok=true; int k=0;
    for (int dy=dy0;dy<dy1;dy+=strip_rows) {
        const int n=dy1-dy<strip_rows?dy1-dy:strip_rows;
        xSemaphoreTake(s_free,portMAX_DELAY);
        uint16_t *o=s_buf[k]; k^=1;
        for (int r=0;r<n;r++) {
            const uint16_t *a=s_shadow+(dy+r)*2*VW+dx0*2,*b=a+VW;
            uint16_t *q=o+r*dw;
            if (native_pixels) { for (int i=0;i<dw;i++) q[i]=a[i*2]; }
            else for (int i=0;i<dw;i++,a+=2,b+=2) {
                const uint16_t v=a[0]; q[i]=(v==a[1]&&v==b[0]&&v==b[1])?v:avg4(v,a[1],b[0],b[1]);
            }
        }
        __atomic_add_fetch(&s_pending,1,__ATOMIC_SEQ_CST);
        if (real_draw(dx0,dy,dx1,dy+n,o)!=ESP_OK) {
            __atomic_sub_fetch(&s_pending,1,__ATOMIC_SEQ_CST); xSemaphoreGive(s_free); ok=false; break;
        }
    }
    r02_dma_drain();
    xSemaphoreGive(s_draw_mtx);
    return ok;
}
static void lcd_native_strip(const void *ctx, uint16_t *out, int x0, int y, int width, int n)
{
    const uint16_t *frame = ctx;
    for (int j = 0; j < n; j++) {
        const uint16_t *src = frame + (y + j) * PW + x0;
        uint16_t *dst = out + j * width;
        for (int x = 0; x < width; x++) dst[x] = __builtin_bswap16(src[x]);
    }
}
bool bsp_lcd_present_native(const uint16_t *frame, const bsp_lcd_rect_t *areas, unsigned count)
{
    if (count && !frame) return false;
    return bsp_lcd_present_strips(areas, count, lcd_native_strip, frame);
}

/* Both native sources use the existing queue, exclusion and two DMA strips.
 * Render the next strip while the panel consumes the previous one. */
bool bsp_lcd_present_strips(const bsp_lcd_rect_t *areas, unsigned count, bsp_lcd_strip_fn fill, const void *ctx)
{
    if (!count) return true;
    if (!fill || !areas) return false;
    for (unsigned i = 0; i < count; i++) {
        const bsp_lcd_rect_t a = areas[i];
        if (a.x0 >= a.x1 || a.x1 > PW || a.y0 >= a.y1 || a.y1 > PW ||
            ((a.x1 - a.x0) & 1)) return false;
    }

    bsp_r02_frame_begin();
    int k = 0;
    bool ok = true;
    for (unsigned i = 0; i < count && ok; i++) {
        const bsp_lcd_rect_t a = areas[i];
        const int width = a.x1 - a.x0, rows = (PW * STRIP_ROWS) / width;
        for (int y = a.y0; y < a.y1; y += rows) {
            const int n = a.y1 - y < rows ? a.y1 - y : rows;
            xSemaphoreTake(s_free, portMAX_DELAY);
            uint16_t *out = s_buf[k];
            k ^= 1;
            fill(ctx, out, a.x0, y, width, n);
            __atomic_add_fetch(&s_pending, 1, __ATOMIC_SEQ_CST);
            if (real_draw(a.x0, y, a.x1, y + n, out) != ESP_OK) {
                strip_lost();
                ok = false;
                break;
            }
            /* While SPI reads the strip, mirror its pixels for rotation and
             * later partial LVGL draws. Never read the mirror back to scale. */
            typedef uint32_t PixelPair __attribute__((__may_alias__));
            for (int j = 0; j < n; j++) {
                const uint16_t *src = out + j * width;
                PixelPair *dst = (PixelPair *)(void *)s_shadow + (y + j) * VW + a.x0;
                for (int x = 0; x < width; x++) {
                    uint32_t pair = (uint32_t)src[x] * 0x10001u;
                    dst[x] = dst[x + PW] = pair;
                }
            }
        }
    }
    r02_dma_drain();
    xSemaphoreGive(s_draw_mtx);
    return ok;
}
static esp_err_t vp_reset(esp_lcd_panel_t *p) { (void)p; return ESP_OK; }
static esp_err_t vp_init(esp_lcd_panel_t *p) { (void)p; return ESP_OK; }
static esp_err_t vp_del(esp_lcd_panel_t *p) { (void)p; return ESP_OK; }
static esp_err_t vp_mirror(esp_lcd_panel_t *p, bool x, bool y) { (void)p; (void)x; (void)y; return ESP_OK; }
static esp_err_t vp_swap(esp_lcd_panel_t *p, bool s) { (void)p; (void)s; return ESP_OK; }
static esp_err_t vp_gap(esp_lcd_panel_t *p, int x, int y) { (void)p; (void)x; (void)y; return ESP_OK; }
static esp_err_t vp_invert(esp_lcd_panel_t *p, bool i) { (void)p; (void)i; return ESP_OK; }
static esp_err_t vp_onoff(esp_lcd_panel_t *p, bool on) { (void)p; io_lock(); esp_err_t r = esp_lcd_panel_disp_on_off(s_real, on); io_unlock(); return r; }
static esp_err_t vp_sleep(esp_lcd_panel_t *p, bool s) { (void)p; io_lock(); esp_err_t r = esp_lcd_panel_disp_sleep(s_real, s); io_unlock(); return r; }

/* the panel IO TamaNest and LVGL see: commands are passed on (TamaNest writes them in the AMOLED's QSPI form,
 * 0x02 << 24 | cmd << 8), the "colour sent" callback is called by real_done */
static esp_err_t vio_tx_param(esp_lcd_panel_io_t *io, int cmd, const void *param, size_t n)
{
    (void)io;
    if (((uint32_t)cmd >> 24) == 0x02u) cmd = (int)(((uint32_t)cmd >> 8) & 0xFFu);
    if (cmd == 0x36) return ESP_OK;                    /* (orientation: bsp_display_rotation_set) */
    io_lock();
    esp_err_t r = esp_lcd_panel_io_tx_param(s_real_io, cmd, param, n);
    io_unlock();
    return r;
}
static esp_err_t vio_rx_param(esp_lcd_panel_io_t *io, int cmd, void *param, size_t n) { (void)io; (void)cmd; memset(param, 0, n); return ESP_OK; }
static esp_err_t vio_tx_color(esp_lcd_panel_io_t *io, int cmd, const void *c, size_t n) { (void)io; (void)cmd; (void)c; (void)n; return ESP_ERR_NOT_SUPPORTED; }
static esp_err_t vio_del(esp_lcd_panel_io_t *io) { (void)io; return ESP_OK; }
static esp_err_t vio_cbs(esp_lcd_panel_io_t *io, const esp_lcd_panel_io_callbacks_t *cbs, void *ctx)
{
    (void)io;
    s_user_cb = cbs ? cbs->on_color_trans_done : NULL;
    s_user_ctx = ctx;
    return ESP_OK;
}
esp_lcd_panel_io_handle_t bsp_display_get_io(void) { return &s_vio; }

/* Colour curve (owner 2026-12-06, compared on a night scene: 2.2 with Waveshare's or the chip's tables looked the
 * same and too pale, 2.5 best): the ST7789V data-sheet gamma tables with the chip's built-in gamma 2.5 (GAMSET 0x04;
 * power-on is 0x01 = 2.2). */
static void curve_send(void)
{
    static const uint8_t DP[14] = { 0xD0, 0x00, 0x02, 0x07, 0x0B, 0x1A, 0x31, 0x54, 0x40, 0x29, 0x12, 0x12, 0x12, 0x17 };
    static const uint8_t DN[14] = { 0xD0, 0x00, 0x02, 0x07, 0x05, 0x25, 0x2D, 0x44, 0x45, 0x1C, 0x18, 0x16, 0x1C, 0x1D };
    const uint8_t g = 0x04;
    esp_lcd_panel_io_tx_param(s_real_io, 0x26, &g, 1);
    esp_lcd_panel_io_tx_param(s_real_io, 0xE0, DP, 14);
    esp_lcd_panel_io_tx_param(s_real_io, 0xE1, DN, 14);
}

esp_err_t bsp_display_new(const bsp_display_config_t *config, esp_lcd_panel_handle_t *ret_panel, esp_lcd_panel_io_handle_t *ret_io)
{
    (void)config;
    s_shadow = heap_caps_calloc(VW * VW, 2, MALLOC_CAP_SPIRAM);
    s_buf[0] = heap_caps_malloc(PW * STRIP_ROWS * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_buf[1] = heap_caps_malloc(PW * STRIP_ROWS * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_free = xSemaphoreCreateCounting(2, 2);
    s_draw_mtx = xSemaphoreCreateMutex();
    s_io_mtx = xSemaphoreCreateMutex();
    if (!s_shadow || !s_buf[0] || !s_buf[1] || !s_free || !s_draw_mtx) return ESP_ERR_NO_MEM;

    const spi_bus_config_t bus = {
        .sclk_io_num = BSP_LCD_SCLK, .mosi_io_num = BSP_LCD_MOSI, .miso_io_num = GPIO_NUM_NC,
        .quadwp_io_num = GPIO_NUM_NC, .quadhd_io_num = GPIO_NUM_NC, .max_transfer_sz = PW * STRIP_ROWS * 2 + 64,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(BSP_LCD_SPI_NUM, &bus, SPI_DMA_CH_AUTO), TAG, "SPI bus");
    esp_lcd_panel_io_spi_config_t io = {
        .cs_gpio_num = BSP_LCD_CS, .dc_gpio_num = BSP_LCD_DC, .spi_mode = 3, .pclk_hz = 40 * 1000 * 1000,
        .trans_queue_depth = 4, .lcd_cmd_bits = 8, .lcd_param_bits = 8, .on_color_trans_done = real_done,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BSP_LCD_SPI_NUM, &io, &s_real_io), TAG, "panel IO");
    const esp_lcd_panel_dev_config_t pc = { .reset_gpio_num = BSP_LCD_RST, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB, .bits_per_pixel = 16 };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(s_real_io, &pc, &s_real), TAG, "ST7789");
    esp_lcd_panel_reset(s_real);
    esp_lcd_panel_init(s_real);
    esp_lcd_panel_invert_color(s_real, true);
    curve_send();                                           /* gamma 2.5: the panel looked washed out at 2.2 */
    /* a black screen before the backlight comes on */
    memset(s_buf[0], 0, PW * STRIP_ROWS * 2);
    for (int y = 0; y < PW; y += STRIP_ROWS) {
        xSemaphoreTake(s_free, portMAX_DELAY);
        __atomic_add_fetch(&s_pending, 1, __ATOMIC_SEQ_CST);
        esp_lcd_panel_draw_bitmap(s_real, 0, y, PW, y + STRIP_ROWS, s_buf[0]);   /* (the same black strip each time) */
    }
    xSemaphoreTake(s_free, portMAX_DELAY); xSemaphoreTake(s_free, portMAX_DELAY);   /* all sent */
    xSemaphoreGive(s_free); xSemaphoreGive(s_free);
    esp_lcd_panel_disp_on_off(s_real, true);
    /* light sleep must not switch the LCD's pins to their sleep set-up (striped / garbled picture after waking,
     * found by Rurounik on this board) */
    static const gpio_num_t keep[] = { BSP_LCD_CS, BSP_LCD_DC, BSP_LCD_RST, BSP_LCD_BACKLIGHT, BSP_LCD_SCLK, BSP_LCD_MOSI, BSP_POWER_LATCH };
    for (unsigned i = 0; i < sizeof keep / sizeof keep[0]; i++) gpio_sleep_sel_dis(keep[i]);

    s_vio.rx_param = vio_rx_param; s_vio.tx_param = vio_tx_param; s_vio.tx_color = vio_tx_color;
    s_vio.del = vio_del; s_vio.register_event_callbacks = vio_cbs;
    s_vpanel.reset = vp_reset; s_vpanel.init = vp_init; s_vpanel.del = vp_del; s_vpanel.draw_bitmap = vp_draw;
    s_vpanel.mirror = vp_mirror; s_vpanel.swap_xy = vp_swap; s_vpanel.set_gap = vp_gap; s_vpanel.invert_color = vp_invert;
    s_vpanel.disp_on_off = vp_onoff; s_vpanel.disp_sleep = vp_sleep;
    if (ret_panel) *ret_panel = &s_vpanel;
    if (ret_io) *ret_io = &s_vio;
    ESP_LOGI(TAG, "ST7789 240x240 ready (TamaNest's 480x480 screen shown at half size)");
    return ESP_OK;
}

/* TamaNest calls ROTATE_270 for the normal way up (keys on top), ROTATE_90 for upside down (keys at the bottom) and
 * ROTATE_0 / ROTATE_180 for the quarter turns (keys on the left / right side). The ST7789 turns the picture itself:
 * MV swaps rows and columns, MX / MY mirror them. The controller has 320 rows of which the panel shows 240, so when
 * its row order is reversed (MY) the picture needs an 80-pixel gap - in y normally, in x once rows and columns are
 * swapped. */
esp_err_t bsp_display_rotation_set(bsp_display_rotation_t rotation)
{
    if (!s_real) return ESP_ERR_INVALID_STATE;
    if ((int)rotation == s_rot) return ESP_OK;
    bool swap = false, mx = false, my = false;
    switch (rotation) {
    case BSP_DISPLAY_ROTATE_90:  mx = my = true; break;          /* half turn */
    case BSP_DISPLAY_ROTATE_0:   swap = true; mx = true; break;  /* keys on the left */
    case BSP_DISPLAY_ROTATE_180: swap = true; my = true; break;  /* keys on the right */
    default: break;                                              /* normal */
    }
    xSemaphoreTake(s_draw_mtx, portMAX_DELAY);
    io_lock();
    esp_lcd_panel_swap_xy(s_real, swap);
    esp_lcd_panel_mirror(s_real, mx, my);
    esp_lcd_panel_set_gap(s_real, (my && swap) ? 80 : 0, (my && !swap) ? 80 : 0);
    io_unlock();
    s_rot = (int)rotation;
    xSemaphoreGive(s_draw_mtx);
    /* redraw everything the right way round from the full-size copy */
    static uint16_t *row;
    if (!row) row = heap_caps_malloc(VW * 2 * 2, MALLOC_CAP_SPIRAM);
    if (row) for (int y = 0; y < VW; y += 2) { memcpy(row, s_shadow + y * VW, VW * 2 * 2); vp_draw(&s_vpanel, 0, y, VW, y + 2, row); }
    ESP_LOGI(TAG, "Display turned (rotation %d)", (int)rotation);
    return ESP_OK;
}

/* ------------------------------------------------------------------------------------------------ LVGL */
/* touch: CST816S (I2C 0x15). Read straight from its registers (0x02: number of touches, 0x03..0x06: x and y,
 * 12 bits each), as LVGL's pointer; panel coordinates (0..239) doubled to TamaNest's 480 x 480 screen. TamaNest
 * releases the chip's reset only while its keyboard is open (BSP_LCD_TOUCH_RST) and turns the point itself when the
 * screen is upside down. */
static lv_indev_t *s_indev;
static i2c_master_dev_handle_t s_tp;
static void tp_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->state = LV_INDEV_STATE_RELEASED;
    if (!s_tp) {
        i2c_device_config_t c = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x15, .scl_speed_hz = 400000 };
        if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &c, &s_tp) != ESP_OK) { s_tp = NULL; return; }
    }
    uint8_t reg = 0x01, bb[6], *b = bb + 1;
    if (i2c_master_transmit_receive(s_tp, &reg, 1, bb, 6, 20) != ESP_OK) return;
    if ((b[0] & 0x0F) == 0) return;
    int x = ((b[1] & 0x0F) << 8) | b[2], y = ((b[3] & 0x0F) << 8) | b[4];
    if (x > PW - 1) x = PW - 1;
    if (y > PW - 1) y = PW - 1;
    data->point.x = x * 2 + 1;
    data->point.y = y * 2 + 1;
    data->state = LV_INDEV_STATE_PRESSED;
}
lv_indev_t *bsp_display_get_input_dev(void) { return s_indev; }
static lv_display_t *s_disp;
lv_display_t *bsp_display_start_with_config(bsp_display_cfg_t *cfg)
{
    BSP_ERROR_CHECK_RETURN_NULL(esp_lv_adapter_init(&cfg->lv_adapter_cfg));
    esp_lcd_panel_handle_t panel; esp_lcd_panel_io_handle_t io;
    BSP_ERROR_CHECK_RETURN_NULL(bsp_display_new(NULL, &panel, &io));
    esp_lv_adapter_display_config_t dc = {
        .panel = panel,
        .panel_io = io,
        .profile = {
            .interface = ESP_LV_ADAPTER_PANEL_IF_OTHER,
            .rotation = cfg->rotation,
            .hor_res = BSP_LCD_H_RES,
            .ver_res = BSP_LCD_V_RES,
            .buffer_height = 16,
            .use_psram = true,
            .enable_ppa_accel = false,
            .require_double_buffer = true,
        },
        .tear_avoid_mode = cfg->tear_avoid_mode,
    };
    s_disp = esp_lv_adapter_register_display(&dc);
    if (!s_disp) return NULL;
    bsp_i2c_init();
    s_indev = lv_indev_create();
    if (s_indev) { lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER); lv_indev_set_read_cb(s_indev, tp_read); lv_indev_set_display(s_indev, s_disp); }
    BSP_ERROR_CHECK_RETURN_NULL(bsp_display_brightness_init());
    ESP_ERROR_CHECK(esp_lv_adapter_start());
    return s_disp;
}
lv_display_t *bsp_display_start(void)
{
    bsp_display_cfg_t cfg = { .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(), .rotation = ESP_LV_ADAPTER_ROTATE_0,
                              .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE };
    return bsp_display_start_with_config(&cfg);
}

bool bsp_display_lock(uint32_t timeout_ms) { return esp_lv_adapter_lock(timeout_ms); }
void bsp_display_unlock(void) { esp_lv_adapter_unlock(); }
