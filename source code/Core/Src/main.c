/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "lvgl.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* ILI9341 2.8" TFT: 240x320, SPI1 (PA5 SCK, PA6 MISO, PA7 MOSI), DC=PA11, CS=PA12, RST=PA15 */
#define ILI9341_HOR_RES       240
#define ILI9341_VER_RES       320
#define ILI9341_BUF_LINES     16        /* flush buffer rows: 240*16*2 = 7.5 KB */
#define ILI9341_SPI_TIMEOUT   200
#define ILI9341_MADCTL        0x00      /* portrait 240x320 (0x08 mirrors the image on this module) */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
RTC_HandleTypeDef hrtc;

SPI_HandleTypeDef hspi1;
SPI_HandleTypeDef hspi2;
SPI_HandleTypeDef hspi3;

TIM_HandleTypeDef htim2;
TIM_HandleTypeDef htim3;

UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */
static lv_disp_t * disp;
static lv_indev_t   * indev;
/* uint32_t keeps the buffer 4-byte aligned as required by LVGL */
static uint32_t disp_buf[(ILI9341_HOR_RES * ILI9341_BUF_LINES) / 2];

static lv_obj_t * arc;
static lv_obj_t * slider;
static lv_obj_t * bar;
static lv_obj_t * temp_label;
static lv_obj_t * clock_label;
static lv_obj_t * chart;
static lv_obj_t * color_label;
static lv_obj_t * led;
static lv_chart_series_t * chart_ser1;
static lv_chart_series_t * chart_ser2;
static lv_obj_t * screen1;
static lv_obj_t * screen2;
static uint32_t led_blink_ms;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_RTC_Init(void);
static void MX_SPI1_Init(void);
static void MX_SPI2_Init(void);
static void MX_SPI3_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_TIM2_Init(void);
static void MX_TIM3_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* ============================ ILI9341 driver ============================ */

static void ili9341_dc(uint8_t level)
{
    HAL_GPIO_WritePin(DC_GPIO_Port, DC_Pin, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void ili9341_cs(uint8_t level)
{
    HAL_GPIO_WritePin(CS_GPIO_Port, CS_Pin, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void ili9341_write_cmd(uint8_t cmd)
{
    ili9341_dc(0);
    ili9341_cs(0);
    HAL_SPI_Transmit(&hspi1, &cmd, 1, ILI9341_SPI_TIMEOUT);
    ili9341_cs(1);
}

static void ili9341_write_data(const uint8_t * data, uint16_t len)
{
    ili9341_dc(1);
    ili9341_cs(0);
    HAL_SPI_Transmit(&hspi1, (uint8_t *)data, len, ILI9341_SPI_TIMEOUT);
    ili9341_cs(1);
}

static void ili9341_set_window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    uint8_t d[4];

    d[0] = (uint8_t)(x1 >> 8);
    d[1] = (uint8_t)x1;
    d[2] = (uint8_t)(x2 >> 8);
    d[3] = (uint8_t)x2;
    ili9341_write_cmd(0x2A);
    ili9341_write_data(d, 4);

    d[0] = (uint8_t)(y1 >> 8);
    d[1] = (uint8_t)y1;
    d[2] = (uint8_t)(y2 >> 8);
    d[3] = (uint8_t)y2;
    ili9341_write_cmd(0x2B);
    ili9341_write_data(d, 4);
}

static void ili9341_set_madctl(uint8_t madctl)
{
    ili9341_write_cmd(0x36);
    ili9341_write_data(&madctl, 1);
}

static void ili9341_init(void)
{
    uint8_t colmod = 0x05;               /* 16-bit/pixel (RGB565) */

    HAL_GPIO_WritePin(RESET_GPIO_Port, RESET_Pin, GPIO_PIN_SET);
    HAL_Delay(100);
    HAL_GPIO_WritePin(RESET_GPIO_Port, RESET_Pin, GPIO_PIN_RESET);
    HAL_Delay(100);
    HAL_GPIO_WritePin(RESET_GPIO_Port, RESET_Pin, GPIO_PIN_SET);
    HAL_Delay(200);

    ili9341_write_cmd(0x01);             /* SWRESET */
    HAL_Delay(150);
    ili9341_write_cmd(0x11);             /* SLPOUT  */
    HAL_Delay(120);
    ili9341_set_madctl(ILI9341_MADCTL);
    ili9341_write_cmd(0x3A);
    ili9341_write_data(&colmod, 1);
    ili9341_write_cmd(0x29);             /* DISPON  */
    HAL_Delay(20);
}

/* ============================ XPT2046 touch driver ============================
 * XPT2046 (resistive) on SPI2: SCK=PB13 MISO=PB14 MOSI=PB15 (SDA), CS=PB12, PENIRQ=PB11
 * Protocol: CS low -> 1 byte command -> XPT2046 shifts out 16 bits (12-bit value MSB
 * first + 4 padding bits). Commands: 0xD2 = X, 0xD0 = Y, 0x90 = pressure. */

static void t_cs(uint8_t level)
{
    HAL_GPIO_WritePin(T_CS_GPIO_Port, T_CS_Pin, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static uint16_t xpt2046_read(uint8_t cmd)
{
    uint8_t tx[3] = {cmd, 0xFF, 0xFF};
    uint8_t rx[3] = {0};

    t_cs(0);
    HAL_SPI_TransmitReceive(&hspi2, tx, rx, 3, ILI9341_SPI_TIMEOUT);
    t_cs(1);

    /* 12-bit result = low nibble of rx[1] (bits 11..8) + high nibble of rx[2] (bits 3..0) */
    return (uint16_t)(((rx[1] & 0x0F) << 8) | ((rx[2] & 0xF0) >> 4));
}

static void touch_read_cb(lv_indev_drv_t * i, lv_indev_data_t * data)
{
    (void)i;

    /* PENIRQ is active low while the finger is on the pad */
    if (HAL_GPIO_ReadPin(T_IRQ_GPIO_Port, T_IRQ_Pin) == GPIO_PIN_RESET) {
        uint16_t x = xpt2046_read(0xD2);
        uint16_t y = xpt2046_read(0xD0);

        data->point.x = (lv_coord_t)((int32_t)x * (ILI9341_HOR_RES - 1) / 4095);
        data->point.y = (lv_coord_t)((int32_t)y * (ILI9341_VER_RES - 1) / 4095);
        if (data->point.x > ILI9341_HOR_RES - 1) data->point.x = ILI9341_HOR_RES - 1;
        if (data->point.y > ILI9341_VER_RES - 1) data->point.y = ILI9341_VER_RES - 1;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->point.x = 0;
        data->point.y = 0;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

/* ============================ LVGL glue ============================ */

static void lv_flush_cb(lv_disp_drv_t * d, const lv_area_t * area, lv_color_t * color_p)
{
    uint32_t px_count = (uint32_t)(area->x2 - area->x1 + 1) * (area->y2 - area->y1 + 1);
    uint32_t i;

    /* 8-bit SPI sends each byte separately: swap the two bytes of every
     * 16-bit pixel so the ILI9341 receives MSB (R channel) first */
    for (i = 0; i < px_count; i++) {
        uint8_t * b = (uint8_t *)&color_p[i];
        uint8_t tmp = b[0];
        b[0] = b[1];
        b[1] = tmp;
    }

    ili9341_set_window((uint16_t)area->x1, (uint16_t)area->y1,
                       (uint16_t)area->x2, (uint16_t)area->y2);
    ili9341_write_cmd(0x2C);             /* RAMWR */
    ili9341_dc(1);
    ili9341_cs(0);
    HAL_SPI_Transmit(&hspi1, (uint8_t *)color_p, (uint16_t)(px_count * 2), ILI9341_SPI_TIMEOUT);
    ili9341_cs(1);

    lv_disp_flush_ready(d);
}

/* 3 buttons (active low, pull-up) as a keypad: PB0=left PB1=enter PB2=right.
 * key value 0 means "no key pressed" */
static void keypad_read_cb(lv_indev_drv_t * i, lv_indev_data_t * data)
{
    uint32_t key = 0;

    if (HAL_GPIO_ReadPin(left_key_GPIO_Port, left_key_Pin) == GPIO_PIN_RESET) {
        key = LV_KEY_LEFT;
    } else if (HAL_GPIO_ReadPin(centr_key_GPIO_Port, centr_key_Pin) == GPIO_PIN_RESET) {
        key = LV_KEY_ENTER;
    } else if (HAL_GPIO_ReadPin(right_key_GPIO_Port, right_key_Pin) == GPIO_PIN_RESET) {
        key = LV_KEY_RIGHT;
    }

    data->key   = key;
    data->state = (key == 0) ? LV_INDEV_STATE_RELEASED : LV_INDEV_STATE_PRESSED;
}

/* ============================ demo events ============================ */

static void slider_event_cb(lv_event_t * e)
{
    int32_t v = lv_slider_get_value(lv_event_get_target(e));

    lv_arc_set_value(arc, v);
    lv_bar_set_value(bar, v, LV_ANIM_ON);
    lv_label_set_text_fmt(temp_label, "%d%%", (int)v);
}

static void btn_next_cb(lv_event_t * e)
{
    (void)e;
    lv_scr_load_anim(screen2, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
}

static void btn_back_cb(lv_event_t * e)
{
    (void)e;
    lv_scr_load_anim(screen1, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 300, 0, false);
}

static void dropdown_event_cb(lv_event_t * e)
{
    static const uint32_t colors[] = {0xFF3B30, 0x34C759, 0x007AFF};
    lv_obj_t * dd = lv_event_get_target(e);
    uint32_t sel = lv_dropdown_get_selected(dd);

    lv_obj_set_style_bg_color(color_label, lv_color_hex(colors[sel]), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(color_label, LV_OPA_COVER, LV_PART_MAIN);
}

/* ============================ demo timers ============================ */

static void clock_timer_cb(lv_timer_t * t)
{
    (void)t;
    RTC_TimeTypeDef time = {0};

    if (HAL_RTC_GetTime(&hrtc, &time, RTC_FORMAT_BIN) == HAL_OK) {
        lv_label_set_text_fmt(clock_label, "%02u:%02u:%02u",
                              time.Hours, time.Minutes, time.Seconds);
    }
}

/* tap on the chart pushes a new random value into both series */
static void chart_event_cb(lv_event_t * e)
{
    (void)e;
    lv_chart_set_next_value(chart, chart_ser1, (int32_t)lv_rand(0, 100));
    lv_chart_set_next_value(chart, chart_ser2, (int32_t)lv_rand(0, 100));
}

static void chart_timer_cb(lv_timer_t * t)
{
    (void)t;
    static int32_t v1 = 50;
    static int32_t v2 = 30;

    v1 += (int32_t)lv_rand(0, 21) - 10;
    v2 += (int32_t)lv_rand(0, 21) - 10;
    if (v1 < 0)   v1 = 0;
    if (v1 > 100) v1 = 100;
    if (v2 < 0)   v2 = 0;
    if (v2 > 100) v2 = 100;

    lv_chart_set_next_value(chart, chart_ser1, v1);
    lv_chart_set_next_value(chart, chart_ser2, v2);
}

static void led_anim_cb(void * obj, int32_t v)
{
    lv_led_set_brightness(obj, (uint8_t)v);
}

/* ============================ MADCTL orientation scan ============================
 * Temporary bring-up aid: shows each candidate orientation for 3 s with a big
 * label. Tell which number looks upright, then it becomes ILI9341_MADCTL. */
static void madctl_scan(void)
{
    static const uint8_t candidates[] = {0x00, 0x08, 0x80, 0x88, 0x04, 0x0C, 0x84, 0x8C};
    lv_obj_t * scr = lv_obj_create(NULL);
    lv_obj_t * lbl;
    uint32_t i;

    lv_obj_set_style_bg_color(scr, lv_color_hex(0x10141C), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    lbl = lv_label_create(scr);
    lv_label_set_text(lbl, "Which one looks upright?");
    lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t * val = lv_label_create(scr);
    lv_obj_set_style_text_font(val, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(val, lv_color_white(), 0);
    lv_obj_center(val);

    lv_scr_load(scr);

    for (i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        ili9341_set_madctl(candidates[i]);
        lv_label_set_text_fmt(val, "MADCTL 0x%02X", candidates[i]);
        uint32_t t0 = lv_tick_get();
        while (lv_tick_elaps(t0) < 3000) {
            lv_timer_handler();
            HAL_Delay(5);
        }
    }
}

/* ============================ screens ============================ */

static void create_screen1(void)
{
    lv_obj_t * scr = lv_obj_create(NULL);
    screen1 = scr;
    lv_obj_t * title;
    lv_obj_t * row;
    lv_obj_t * sw;
    lv_obj_t * cb;
    lv_obj_t * btn;
    lv_group_t * group = lv_group_get_default();

    /* screen background */
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x10141C), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    title = lv_label_create(scr);
    lv_label_set_text(title, "LVGL on STM32L152");
    lv_obj_set_pos(title, 8, 6);

    clock_label = lv_label_create(scr);
    lv_label_set_text(clock_label, "--:--:--");
    lv_obj_set_pos(clock_label, 172, 6);

    /* arc: shows the "value" driven by the slider below */
    arc = lv_arc_create(scr);
    lv_obj_set_size(arc, 150, 150);
    lv_obj_set_pos(arc, 45, 28);
    lv_arc_set_value(arc, 65);

    temp_label = lv_label_create(scr);
    lv_obj_set_size(temp_label, 150, 60);
    lv_obj_set_pos(temp_label, 45, 78);
    lv_obj_set_style_text_font(temp_label, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(temp_label, lv_color_white(), 0);
    lv_obj_set_style_text_align(temp_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(temp_label, "65%");

    /* slider drives arc + bar + label (see slider_event_cb) */
    slider = lv_slider_create(scr);
    lv_obj_set_size(slider, 200, 24);
    lv_obj_set_pos(slider, 20, 196);
    lv_slider_set_value(slider, 65, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    bar = lv_bar_create(scr);
    lv_obj_set_size(bar, 200, 20);
    lv_obj_set_pos(bar, 20, 230);
    lv_bar_set_value(bar, 65, LV_ANIM_OFF);

    row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 200, 30);
    lv_obj_set_pos(row, 20, 260);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    sw = lv_switch_create(row);
    lv_obj_add_state(sw, LV_STATE_CHECKED);

    cb = lv_checkbox_create(row);
    lv_checkbox_set_text(cb, "Notify");

    /* button: navigates to the second screen */
    btn = lv_btn_create(scr);
    lv_obj_set_size(btn, 200, 34);
    lv_obj_set_pos(btn, 20, 294);
    lv_obj_add_event_cb(btn, btn_next_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, "Widgets  >>");
    lv_obj_center(btn_label);

    /* keypad navigation with the 3 physical buttons */
    lv_group_add_obj(group, slider);
    lv_group_add_obj(group, arc);
    lv_group_add_obj(group, sw);
    lv_group_add_obj(group, cb);
    lv_group_add_obj(group, btn);
}

static void create_screen2(void)
{
    lv_obj_t * scr = lv_obj_create(NULL);
    screen2 = scr;
    lv_obj_t * back;
    lv_obj_t * title;
    lv_obj_t * roller;
    lv_obj_t * dd;
    lv_obj_t * lbl;
    lv_group_t * group = lv_group_get_default();

    lv_obj_set_style_bg_color(scr, lv_color_hex(0x10141C), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    back = lv_btn_create(scr);
    lv_obj_set_size(back, 70, 28);
    lv_obj_set_pos(back, 8, 6);
    lv_obj_add_event_cb(back, btn_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * back_label = lv_label_create(back);
    lv_label_set_text(back_label, "<< Back");
    lv_obj_center(back_label);

    title = lv_label_create(scr);
    lv_label_set_text(title, "Widget gallery");
    lv_obj_set_pos(title, 96, 11);

    /* live chart: two series updated every 400 ms by chart_timer_cb */
    chart = lv_chart_create(scr);
    lv_obj_set_size(chart, 200, 90);
    lv_obj_set_pos(chart, 20, 44);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, 8);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    chart_ser1 = lv_chart_add_series(chart, lv_color_hex(0x34C759), LV_CHART_AXIS_PRIMARY_Y);
    chart_ser2 = lv_chart_add_series(chart, lv_color_hex(0x007AFF), LV_CHART_AXIS_PRIMARY_Y);
    lv_obj_add_event_cb(chart, chart_event_cb, LV_EVENT_CLICKED, NULL);
    for (int i = 0; i < 8; i++) {
        lv_chart_set_next_value(chart, chart_ser1, 40 + (i % 3) * 10);
        lv_chart_set_next_value(chart, chart_ser2, 30 + (i % 4) * 8);
    }

    roller = lv_roller_create(scr);
    lv_obj_set_size(roller, 90, 48);
    lv_obj_set_pos(roller, 20, 148);
    lv_roller_set_options(roller, "0\n1\n2\n3\n4", LV_ROLLER_MODE_NORMAL);

    dd = lv_dropdown_create(scr);
    lv_obj_set_size(dd, 90, 34);
    lv_obj_set_pos(dd, 130, 154);
    lv_dropdown_set_options(dd, "Red\nGreen\nBlue");
    lv_obj_add_event_cb(dd, dropdown_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    color_label = lv_label_create(scr);
    lv_obj_set_size(color_label, 200, 30);
    lv_obj_set_pos(color_label, 20, 206);
    lv_obj_set_style_text_align(color_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(color_label, lv_color_white(), 0);
    lv_label_set_text(color_label, "dropdown selects the background");

    /* animated LED: lv_anim + lv_rand driven timers */
    led = lv_led_create(scr);
    lv_obj_set_size(led, 28, 28);
    lv_obj_set_pos(led, 24, 252);
    lv_led_set_color(led, lv_color_hex(0x34C759));

    lbl = lv_label_create(scr);
    lv_obj_set_pos(lbl, 64, 258);
    lv_label_set_text(lbl, "lv_led + lv_anim breathing");

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, led);
    lv_anim_set_values(&a, LV_LED_BRIGHT_MAX, LV_LED_BRIGHT_MIN);
    lv_anim_set_time(&a, 900);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&a, led_anim_cb);
    lv_anim_start(&a);

    lv_group_add_obj(group, back);
    lv_group_add_obj(group, roller);
    lv_group_add_obj(group, dd);
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_RTC_Init();
  MX_SPI1_Init();
  MX_SPI2_Init();
  MX_SPI3_Init();
  MX_USART1_UART_Init();
  MX_USART2_UART_Init();
  MX_TIM2_Init();
  MX_TIM3_Init();
  /* USER CODE BEGIN 2 */
  /* Bring the display out of reset and initialize the ILI9341 */
  ili9341_init();

  /* LVGL: display and input device (tick source: HAL_GetTick via lv_conf.h) */
  lv_init();

  static lv_disp_draw_buf_t draw_buf;
  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = ILI9341_HOR_RES;
  disp_drv.ver_res = ILI9341_VER_RES;
  disp_drv.flush_cb = lv_flush_cb;
  lv_disp_draw_buf_init(&draw_buf, disp_buf, NULL, ILI9341_HOR_RES * ILI9341_BUF_LINES);
  disp_drv.draw_buf = &draw_buf;
  disp = lv_disp_drv_register(&disp_drv);

  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_KEYPAD;
  indev_drv.read_cb = keypad_read_cb;
  indev = lv_indev_drv_register(&indev_drv);

  /* XPT2046 resistive touch on SPI2 */
  static lv_indev_drv_t touch_drv;
  lv_indev_drv_init(&touch_drv);
  touch_drv.type = LV_INDEV_TYPE_POINTER;
  touch_drv.read_cb = touch_read_cb;
  lv_indev_drv_register(&touch_drv);

  /* Note: the dark theme (blue primary, red secondary) is applied by
   * lv_disp_drv_register() itself; calling lv_theme_default_init again
   * would just create an unused second theme */

  /* Find the correct panel orientation (remove once ILI9341_MADCTL is known) */
  madctl_scan();

  /* Demo UI.
   * lv_disp_drv_register() already created its own default screen and set it
   * active, so the real UI screen has to be loaded explicitly */
  create_screen1();
  create_screen2();
  lv_scr_load(screen1);
  lv_timer_create(clock_timer_cb, 500, NULL);
  lv_timer_create(chart_timer_cb, 400, NULL);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    lv_timer_handler();

    if (lv_tick_elaps(led_blink_ms) >= 500) {
      led_blink_ms = lv_tick_get();
      HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
    }

    HAL_Delay(5);
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_LSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.LSIState = RCC_LSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL6;
  RCC_OscInitStruct.PLL.PLLDIV = RCC_PLL_DIV3;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_RTC;
  PeriphClkInit.RTCClockSelection = RCC_RTCCLKSOURCE_LSI;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief RTC Initialization Function
  * @param None
  * @retval None
  */
static void MX_RTC_Init(void)
{

  /* USER CODE BEGIN RTC_Init 0 */

  /* USER CODE END RTC_Init 0 */

  RTC_TimeTypeDef sTime = {0};
  RTC_DateTypeDef sDate = {0};
  RTC_TamperTypeDef sTamper = {0};

  /* USER CODE BEGIN RTC_Init 1 */

  /* USER CODE END RTC_Init 1 */

  /** Initialize RTC Only
  */
  hrtc.Instance = RTC;
  hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  hrtc.Init.AsynchPrediv = 127;
  hrtc.Init.SynchPrediv = 255;
  hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
  hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
  hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
  if (HAL_RTC_Init(&hrtc) != HAL_OK)
  {
    Error_Handler();
  }

  /* USER CODE BEGIN Check_RTC_BKUP */

  /* USER CODE END Check_RTC_BKUP */

  /** Initialize RTC and set the Time and Date
  */
  sTime.Hours = 0;
  sTime.Minutes = 0;
  sTime.Seconds = 0;
  sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
  sTime.StoreOperation = RTC_STOREOPERATION_RESET;
  if (HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BIN) != HAL_OK)
  {
    Error_Handler();
  }
  sDate.WeekDay = RTC_WEEKDAY_MONDAY;
  sDate.Month = RTC_MONTH_JANUARY;
  sDate.Date = 1;
  sDate.Year = 0;

  if (HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BIN) != HAL_OK)
  {
    Error_Handler();
  }

  /** Enable the RTC Tamper 2
  */
  sTamper.Tamper = RTC_TAMPER_2;
  sTamper.Trigger = RTC_TAMPERTRIGGER_RISINGEDGE;
  sTamper.Filter = RTC_TAMPERFILTER_DISABLE;
  sTamper.SamplingFrequency = RTC_TAMPERSAMPLINGFREQ_RTCCLK_DIV32768;
  sTamper.PrechargeDuration = RTC_TAMPERPRECHARGEDURATION_1RTCCLK;
  sTamper.TamperPullUp = RTC_TAMPER_PULLUP_ENABLE;
  sTamper.TimeStampOnTamperDetection = RTC_TIMESTAMPONTAMPERDETECTION_ENABLE;
  if (HAL_RTCEx_SetTamper(&hrtc, &sTamper) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN RTC_Init 2 */

  /* USER CODE END RTC_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief SPI2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI2_Init(void)
{

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */

}

/**
  * @brief SPI3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI3_Init(void)
{

  /* USER CODE BEGIN SPI3_Init 0 */

  /* USER CODE END SPI3_Init 0 */

  /* USER CODE BEGIN SPI3_Init 1 */

  /* USER CODE END SPI3_Init 1 */
  /* SPI3 parameter configuration*/
  hspi3.Instance = SPI3;
  hspi3.Init.Mode = SPI_MODE_MASTER;
  hspi3.Init.Direction = SPI_DIRECTION_2LINES;
  hspi3.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi3.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi3.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi3.Init.NSS = SPI_NSS_SOFT;
  hspi3.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi3.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi3.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi3.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi3.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI3_Init 2 */

  /* USER CODE END SPI3_Init 2 */

}

/**
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 32000-1;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 1000-1;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */

}

/**
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */

  /* USER CODE END TIM3_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 0;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 31999;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 16000;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */

  /* USER CODE END TIM3_Init 2 */
  HAL_TIM_MspPostInit(&htim3);

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, T_CS_Pin|NRF_CE_Pin|NRF_CSN_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, DC_Pin|CS_Pin|RESET_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : left_key_Pin centr_key_Pin right_key_Pin */
  GPIO_InitStruct.Pin = left_key_Pin|centr_key_Pin|right_key_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pins : T_IRQ_Pin NRF_IRQ_Pin */
  GPIO_InitStruct.Pin = T_IRQ_Pin|NRF_IRQ_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : T_CS_Pin */
  GPIO_InitStruct.Pin = T_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(T_CS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : DC_Pin CS_Pin RESET_Pin */
  GPIO_InitStruct.Pin = DC_Pin|CS_Pin|RESET_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : LED_Pin */
  GPIO_InitStruct.Pin = LED_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(LED_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : NRF_CE_Pin NRF_CSN_Pin */
  GPIO_InitStruct.Pin = NRF_CE_Pin|NRF_CSN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
