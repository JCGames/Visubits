#include "../include/cam.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <hal/clk_gate_ll.h>
#include <sdkconfig.h>
#include <esp_log.h>
#include <esp_heap_caps.h>

#include <driver/gpio.h>
#include <rom/gpio.h>
#include <hal/gpio_ll.h>

#include <soc/lcd_cam_struct.h>

#include <hal/dma_types.h>
#include <soc/gdma_reg.h>
#include <soc/gdma_struct.h>
#include <soc/gdma_periph.h>
#if __has_include("esp_private/gdma.h")
#include "esp_private/gdma.h"
#endif

#include <esp_private/periph_ctrl.h>

#include "../include/panic.h"
#include "cam.h"

#if CONFIG_LCD_CAM_ISR_IRAM_SAFE
#define CAMERA_ISR_IRAM_FLAG ESP_INTR_FLAG_IRAM
#else
#define CAMERA_ISR_IRAM_FLAG 0
#endif

#define ALIGNMENT_SRAM 4

static char* TAG = "cam";

intr_handle_t cam_intr_handle = NULL;
intr_handle_t gdma_intr_handle = NULL;

gdma_channel_handle_t dma_channel_handle = NULL;
dma_descriptor_t* dma_descriptors = NULL;
uint8_t* dma_buffer = NULL;
int dma_channel_id = -1;
uint32_t descriptor_count = 1;
uint32_t descriptor_buffer_size = 512;

void init(cam_config_t* config);
void setup_clock(cam_config_t* config);
void setup_pins(cam_config_t* config);
void setup_interrupts(cam_config_t* config);
void setup_gdma(cam_config_t* config);

#pragma region Interrupts

// currently unused interrupt
static void IRAM_ATTR vsync_intr_handler(void* arg) { }

#pragma endregion

#pragma region Helper Methods

static dma_descriptor_t* allocate_dma_descriptors(uint32_t descriptor_count, uint16_t size, uint8_t *buffer);

void get_conv_mode(const cam_data_conv_mode_t mode, volatile lcd_cam_cam_rgb_yuv_reg_t* config);

/// @brief Helper function for routing gpio pin to signal input.
esp_err_t route_gpio_in_to_signal(uint32_t gpio_pin, uint32_t signal_idx, bool inverted);

/// @brief Helper function for routing gpio pin to signal output.
esp_err_t route_gpio_out_to_signal(uint32_t gpio_pin, uint32_t signal_idx, bool inverted);

esp_err_t route_output_signal_to_input_signal(uint32_t gpio_pin, uint32_t signal_idx_out, uint32_t signal_idx_in, bool inverted);

esp_err_t set_input_to_constant_high(uint32_t signal_idx);
esp_err_t set_input_to_constant_low(uint32_t signal_idx);

#pragma endregion

void cam_config(cam_config_t* config)
{
    descriptor_buffer_size = config->dma.node_buffer_size;
    descriptor_count = config->dma.node_count;

    // enable the lcd_cam module
    if (!periph_ll_periph_enabled(PERIPH_LCD_CAM_MODULE))
    {
        periph_ll_disable_clk_set_rst(PERIPH_LCD_CAM_MODULE);
        periph_ll_enable_clk_clear_rst(PERIPH_LCD_CAM_MODULE);
    }

    if (dma_channel_id >= 0)
    {
        LCD_CAM.cam_ctrl1.cam_start = 0; // stop the camera
        GDMA.channel[dma_channel_id].in.link.stop = 1;
    }

    if (cam_intr_handle != NULL)
    {
        esp_intr_free(cam_intr_handle);
        cam_intr_handle = NULL;
    }

    if (gdma_intr_handle != NULL)
    {
        esp_intr_free(gdma_intr_handle);
        gdma_intr_handle = NULL;
    }

    if (dma_channel_handle != NULL)
    {
        gdma_del_channel(dma_channel_handle);
        dma_channel_handle = NULL;
    }

    // free memory if needed
    if (dma_descriptors != NULL)
    {
        heap_caps_free(dma_descriptors);
        dma_descriptors = NULL;
    }

    if (dma_buffer != NULL)
    {
        heap_caps_free(dma_buffer);
        dma_buffer = NULL;
    }

    init(config);

    setup_clock(config);

    setup_pins(config);

    LCD_CAM.cam_ctrl1.cam_vh_de_mode_en = 0; // we are not using vsync or hsync, should be configurable

    LCD_CAM.cam_ctrl.cam_update = 1;

    LCD_CAM.cam_ctrl1.cam_reset = 1;
    LCD_CAM.cam_ctrl1.cam_reset = 0;
    LCD_CAM.cam_ctrl1.cam_afifo_reset = 1;
    LCD_CAM.cam_ctrl1.cam_afifo_reset = 0;

    setup_interrupts(config);

    setup_gdma(config);
}

void cam_acquire()
{
    // Stop the Camera
    LCD_CAM.cam_ctrl1.cam_start = 0;
    
    // Reset GDMA
    GDMA.channel[dma_channel_id].in.link.stop = 1;
    GDMA.channel[dma_channel_id].in.conf0.in_rst = 1;
    GDMA.channel[dma_channel_id].in.conf0.in_rst = 0;

    // Reset GDMA interrupts
    GDMA.channel[dma_channel_id].in.int_clr.in_suc_eof = 1;
    GDMA.channel[dma_channel_id].in.int_ena.in_suc_eof = 1;

    // Reset GDMA address pointer
    GDMA.channel[dma_channel_id].in.link.addr = ((uint32_t)&dma_descriptors[0]) & 0xfffff;

    // Restart GDMA channel
    GDMA.channel[dma_channel_id].in.link.start = 1;

    LCD_CAM.cam_ctrl1.cam_reset = 1;
    LCD_CAM.cam_ctrl1.cam_reset = 0;
    LCD_CAM.cam_ctrl1.cam_afifo_reset = 1;
    LCD_CAM.cam_ctrl1.cam_afifo_reset = 0;

    LCD_CAM.cam_ctrl.cam_update = 1;
    LCD_CAM.cam_ctrl1.cam_start = 1;

    // workaround to start the camera reading, eventhough we are not using the vsync interrupt ¯\_(ツ)_/¯
    esp_rom_delay_us(100);
    gpio_matrix_in(GPIO_MATRIX_CONST_ZERO_INPUT, CAM_V_SYNC_IDX, false);
    esp_rom_delay_us(100);
    gpio_matrix_in(GPIO_MATRIX_CONST_ONE_INPUT, CAM_V_SYNC_IDX, false);
}

int cam_dma_get_chan_from_arg(void* arg)
{
    return ((int*)arg)[0];
}

bool cam_dma_is_eof(int channel)
{
    return GDMA.channel[channel].in.int_st.in_suc_eof;
}

uint32_t cam_dma_get_address(int channel)
{
    return GDMA.channel[channel].in.suc_eof_des_addr;
}

dma_descriptor_t* cam_dma_get_dma_descriptor(uint32_t address)
{
    return (dma_descriptor_t*)address;
}

// uint32_t cam_dma_get_descriptor_count()
// {
//     return dma_descriptor_count;
// }

uint32_t cam_dma_get_buffer_size()
{
    return descriptor_buffer_size;
}

// dma_descriptor_t* cam_dma_get_descriptors()
// {
//     return dma_descriptors;
// }

void cam_dma_reset_intr(int channel)
{
    GDMA.channel[channel].in.int_clr.in_suc_eof = 1; // clear interrupt
}


void init(cam_config_t* config)
{
    LCD_CAM.cam_rgb_yuv.val = 0; // clear the register
    LCD_CAM.cam_ctrl.val = 0; // clear cam control register
    LCD_CAM.cam_ctrl1.val = 0; // clear cam control 1 register
    LCD_CAM.cam_ctrl1.cam_reset = 1; // reset CAM bus

    // LCD_CAM.cam_rgb_yuv.cam_conv_8bits_data_inv = 0;

    if (config->data_conv_config.data_conv != CAM_DATA_CONV_BYPASS)
    {
        LCD_CAM.cam_rgb_yuv.cam_conv_bypass = config->data_conv_config.data_conv;
        LCD_CAM.cam_rgb_yuv.cam_conv_data_in_mode = 1;
        LCD_CAM.cam_rgb_yuv.cam_conv_data_out_mode = 1;
        LCD_CAM.cam_rgb_yuv.cam_conv_mode_8bits_on = config->width == CAM_WIDTH_8_BIT;
        LCD_CAM.cam_rgb_yuv.cam_conv_protocol_mode = config->data_conv_config.data_conv_std;
        get_conv_mode(config->data_conv_config.data_conv_mode, &LCD_CAM.cam_rgb_yuv);
    }
    
    // last stuff to setup
    LCD_CAM.cam_ctrl.cam_bit_order = config->bit_order;
    LCD_CAM.cam_ctrl.cam_byte_order = config->byte_order;
    // LCD_CAM.cam_ctrl.cam_stop_en = 1;
    // LCD_CAM.cam_ctrl.cam_vs_eof_en = 0; // don't care
    // LCD_CAM.cam_ctrl.cam_vsync_filter_thres = 0; // don't care

    LCD_CAM.cam_ctrl1.cam_2byte_en = config->width;
    LCD_CAM.cam_ctrl1.cam_rec_data_bytelen = config->dma.node_buffer_size - 1;
    // LCD_CAM.cam_ctrl1.cam_clk_inv = 0; // no need to invert
    // LCD_CAM.cam_ctrl1.cam_de_inv = 0; // no need to invert
    // LCD_CAM.cam_ctrl1.cam_hsync_inv = 0; // no need to invert
    // LCD_CAM.cam_ctrl1.cam_vsync_inv = 0; // no need to invert
    // LCD_CAM.cam_ctrl1.cam_line_int_num = 0; // disable line interrupt
    // LCD_CAM.cam_ctrl1.cam_vsync_filter_en = 0; // disable vsync filter
}

void setup_clock(cam_config_t* config)
{   
    uint32_t clk_freq_hz = 0;

    switch (config->clock)
    {
        case CAM_CLK_DISABLED:
            LCD_CAM.cam_ctrl.cam_clk_sel = config->clock;
            return;
        case CAM_CLK_XTAL_CLK:
            clk_freq_hz = 40 * 1000 * 1000;
            break;
        case CAM_CLK_PLL_D2_CLK:
            clk_freq_hz = 240 * 1000 * 1000;
            break;
        case CAM_CLK_PLL_F160M_CLK:
            clk_freq_hz = 160 * 1000 * 1000;
            break;
    }

    // error checks
    if (config->desired_clock_speed_hz > clk_freq_hz)
        PANIC(TAG, "The desired clock speed is to high for the selected clock.");
    else if (config->desired_clock_speed_hz == 0)
        PANIC(TAG, "Desired clock speed should not be 0.");

    uint8_t a = 0;
    uint8_t b = 0;
    uint32_t N = clk_freq_hz / config->desired_clock_speed_hz;

    // error check
    if (N > 255)
        PANIC(TAG, "The desired frequency chosen is too small. Minimum frequency for current settings would be: %lu", clk_freq_hz / 255);

    int32_t actual_freq = clk_freq_hz / N;

    // error checks
    if (config->width == CAM_WIDTH_8_BIT && actual_freq >= 80 * 1000 * 1000)
        PANIC(TAG, "The calculated frequency of %lu is too high for the current settings.", actual_freq);
    else if (config->width == CAM_WIDTH_8_BIT && config->data_conv_config.data_conv != CAM_DATA_CONV_BYPASS && actual_freq >= 60 * 1000 * 1000)
        PANIC(TAG, "The calculated frequency of %lu is too high for the current settings.", actual_freq);
    else if (config->width == CAM_WIDTH_16_BIT && actual_freq >= 40 * 1000 * 1000)
        PANIC(TAG, "The calculated frequency of %lu is too high for the current settings.", actual_freq);
    else if (config->width == CAM_WIDTH_16_BIT && config->data_conv_config.data_conv != CAM_DATA_CONV_BYPASS && actual_freq >= 30 * 1000 * 1000)
        PANIC(TAG, "The calculated frequency of %lu is too high for the current settings.", actual_freq);

    // Flcd_clk = Flcd_clk_s / (N + b/a)
    LCD_CAM.cam_ctrl.cam_clk_sel = config->clock;
    LCD_CAM.cam_ctrl.cam_clkm_div_a = a; // when both a and b are 0
    LCD_CAM.cam_ctrl.cam_clkm_div_b = b; // perform integer division
    LCD_CAM.cam_ctrl.cam_clkm_div_num = N;
}

void setup_pins(cam_config_t* config)
{
    switch (config->mode)
    {
        case CAM_MODE_SELF_HOSTED:
            ESP_ERROR_CHECK(route_output_signal_to_input_signal(config->gpio_pin_map.clk_gpio_pin, CAM_CLK_IDX, CAM_PCLK_IDX, false));

            ESP_ERROR_CHECK(route_gpio_in_to_signal(GPIO_MATRIX_CONST_ONE_INPUT, CAM_H_ENABLE_IDX, false));
            ESP_ERROR_CHECK(route_gpio_in_to_signal(GPIO_MATRIX_CONST_ONE_INPUT, CAM_H_SYNC_IDX, false));
            ESP_ERROR_CHECK(route_gpio_in_to_signal(GPIO_MATRIX_CONST_ONE_INPUT, CAM_V_SYNC_IDX, false));
            break;
        case CAM_MODE_MASTER:
            ESP_ERROR_CHECK(route_gpio_out_to_signal(config->gpio_pin_map.clk_gpio_pin, CAM_CLK_IDX, false));
            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.pclk_gpio_pin, CAM_PCLK_IDX, false));
            
            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.h_enable_gpio_pin, CAM_H_ENABLE_IDX, false));
            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.h_sync_gpio_pin, CAM_H_SYNC_IDX, false));
            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.v_sync_gpio_pin, CAM_V_SYNC_IDX, false));
            break;
        case CAM_MODE_SLAVE:
            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.pclk_gpio_pin, CAM_PCLK_IDX, false));

            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.h_enable_gpio_pin, CAM_H_ENABLE_IDX, false));
            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.h_sync_gpio_pin, CAM_H_SYNC_IDX, false));
            ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.v_sync_gpio_pin, CAM_V_SYNC_IDX, false));
            break;
    }

    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in0_gpio_pin, CAM_DATA_IN0_IDX, false));
    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in1_gpio_pin, CAM_DATA_IN1_IDX, false));
    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in2_gpio_pin, CAM_DATA_IN2_IDX, false));
    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in3_gpio_pin, CAM_DATA_IN3_IDX, false));
    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in4_gpio_pin, CAM_DATA_IN4_IDX, false));
    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in5_gpio_pin, CAM_DATA_IN5_IDX, false));
    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in6_gpio_pin, CAM_DATA_IN6_IDX, false));
    ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in7_gpio_pin, CAM_DATA_IN7_IDX, false));

    if (config->width == CAM_WIDTH_16_BIT)
    {
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in8_gpio_pin, CAM_DATA_IN8_IDX, false));
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in9_gpio_pin, CAM_DATA_IN9_IDX, false));
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in10_gpio_pin, CAM_DATA_IN10_IDX, false));
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in11_gpio_pin, CAM_DATA_IN11_IDX, false));
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in12_gpio_pin, CAM_DATA_IN12_IDX, false));
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in13_gpio_pin, CAM_DATA_IN13_IDX, false));
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in14_gpio_pin, CAM_DATA_IN14_IDX, false));
        ESP_ERROR_CHECK(route_gpio_in_to_signal(config->gpio_pin_map.data_in15_gpio_pin, CAM_DATA_IN15_IDX, false));
    }
}

void setup_interrupts(cam_config_t* config)
{
    LCD_CAM.cam_ctrl.cam_line_int_en = 0; // disable line interrupt
    LCD_CAM.lc_dma_int_ena.cam_vsync_int_ena = 0; // disable vsync interrupt

    // for some reason setting up this interrupt is required
    // but lets just keep it disabled, probably needs to be configurable
    esp_err_t err = esp_intr_alloc(
        ETS_LCD_CAM_INTR_SOURCE, 
        ESP_INTR_FLAG_INTRDISABLED | ESP_INTR_FLAG_LEVEL1 | ESP_INTR_FLAG_IRAM, 
        &vsync_intr_handler, 
        NULL, 
        &cam_intr_handle);

    if (cam_intr_handle == NULL || err != ESP_OK) PANIC(TAG, "Failed to allocate LCD_CAM interrupt");
    if (esp_intr_enable(cam_intr_handle) != ESP_OK) PANIC(TAG, "Failed to enable LCD_CAM interrupt");
}

void setup_gdma(cam_config_t* config)
{
    // allocate a new buffer
    uint32_t dma_buffer_size = config->dma.node_count * config->dma.node_buffer_size;
    dma_buffer = NULL;
    dma_descriptors = NULL;
    dma_buffer = (uint8_t*)heap_caps_malloc(dma_buffer_size * sizeof(uint8_t), MALLOC_CAP_DMA);

    if (dma_buffer == NULL) PANIC(TAG, "Failed to allocate a buffer.");

    // allocate DMA descriptors in a circular buffer
    dma_descriptors = allocate_dma_descriptors(config->dma.node_count, config->dma.node_buffer_size, dma_buffer);
    if (dma_descriptors == NULL) PANIC(TAG, "DMA descriptor malloc failed");
    
    // alloc rx gdma channel
    gdma_channel_alloc_config_t rx_alloc_config = {
        .direction = GDMA_CHANNEL_DIRECTION_RX,
        .sibling_chan = NULL
    };
    esp_err_t ret = gdma_new_ahb_channel(&rx_alloc_config, &dma_channel_handle);
    if (ret != ESP_OK) PANIC(TAG, "Can't find available GDMA channel.");

    ret = gdma_get_channel_id(dma_channel_handle, &dma_channel_id); // get the DMA channel number
    if (ret != ESP_OK) PANIC(TAG, "Can't get GDMA channel number.");

    // enable GDMA module
    if (!periph_ll_periph_enabled(PERIPH_GDMA_MODULE))
    {
        periph_ll_disable_clk_set_rst(PERIPH_GDMA_MODULE);
        periph_ll_enable_clk_clear_rst(PERIPH_GDMA_MODULE);
    }

    esp_err_t ret_gdma_intr = ESP_OK;
    ret_gdma_intr = esp_intr_alloc_intrstatus(
        gdma_periph_signals.groups[0].pairs[dma_channel_id].rx_irq_id,
        ESP_INTR_FLAG_LOWMED | ESP_INTR_FLAG_SHARED | CAMERA_ISR_IRAM_FLAG,
        (uint32_t)&GDMA.channel[dma_channel_id].in.int_st, GDMA_IN_SUC_EOF_CH0_INT_ST_M,
        config->data_received_intr, &dma_channel_id, &gdma_intr_handle);

    if (ret_gdma_intr != ESP_OK) ESP_LOGE(TAG, "DMA interrupt allocation of camera failed.");
    if (esp_intr_enable(gdma_intr_handle) != ESP_OK) ESP_LOGE(TAG, "Failed to enable GDMA interrupt.");

    // reset GDMA channel
    GDMA.channel[dma_channel_id].in.int_clr.val = ~0; // clear all interrupts
    GDMA.channel[dma_channel_id].in.int_ena.val = 0;

    GDMA.channel[dma_channel_id].in.conf0.val = 0;
    GDMA.channel[dma_channel_id].in.conf0.in_rst = 1;
    GDMA.channel[dma_channel_id].in.conf0.in_rst = 0;

    // configure GDMA channel with the first DMA descriptor
    GDMA.channel[dma_channel_id].in.link.addr = ((uint32_t)&dma_descriptors[0]) & 0xfffff;

    GDMA.channel[dma_channel_id].in.peri_sel.sel = 5; // peripheral number 5 is LCD_CAM

    // no need to use burst mode until now
    GDMA.channel[dma_channel_id].in.conf0.indscr_burst_en = 0;
    GDMA.channel[dma_channel_id].in.conf0.in_data_burst_en = 0;

    GDMA.channel[dma_channel_id].in.conf1.in_check_owner = 0; // disabling check owner

    GDMA.channel[dma_channel_id].in.link.start = 1; // start GDMA channel
}

static dma_descriptor_t* allocate_dma_descriptors(uint32_t descriptor_count, uint16_t size, uint8_t *buffer)
{
    dma_descriptor_t* descriptors = (dma_descriptor_t*)heap_caps_aligned_calloc(
        ALIGNMENT_SRAM,
        1, 
        descriptor_count * sizeof(dma_descriptor_t), 
        MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);

    if (descriptors == NULL)
    {
        ESP_LOGE(TAG, "Unable to allocate any descriptors.");
        return descriptors;
    }

    for (int i = 0; i < descriptor_count; ++i)
    {
        descriptors[i].dw0.owner = DMA_DESCRIPTOR_BUFFER_OWNER_CPU;
        descriptors[i].dw0.suc_eof = 0;
        descriptors[i].next = &descriptors[i + 1];
        descriptors[i].dw0.size = size;
        descriptors[i].dw0.length = size;
        descriptors[i].buffer = (buffer + size * i);
    }

    descriptors[descriptor_count - 1].dw0.suc_eof = 1;
    descriptors[descriptor_count - 1].next = NULL;
    return descriptors;
}

esp_err_t route_gpio_in_to_signal(uint32_t gpio_pin, uint32_t signal_idx, bool inverted)
{
    bool isInvalidGpioPin = gpio_pin > 48 && gpio_pin != GPIO_MATRIX_CONST_ONE_INPUT && gpio_pin != GPIO_MATRIX_CONST_ZERO_INPUT;
    if (isInvalidGpioPin || signal_idx > 255) return ESP_ERR_INVALID_ARG;
    
    if (gpio_pin <= 48)
    {
        PIN_FUNC_SELECT(GPIO_PIN_MUX_REG[gpio_pin], PIN_FUNC_GPIO); // don't know what this does
        gpio_set_direction((gpio_num_t)gpio_pin, GPIO_MODE_INPUT);
        gpio_set_pull_mode((gpio_num_t)gpio_pin, GPIO_FLOATING);
    }
    
    gpio_matrix_in(gpio_pin, signal_idx, inverted);

    return ESP_OK;
}

esp_err_t route_gpio_out_to_signal(uint32_t gpio_pin, uint32_t signal_idx, bool inverted)
{
    bool isInvalidGpioPin = gpio_pin > 48 && gpio_pin != GPIO_MATRIX_CONST_ONE_INPUT && gpio_pin != GPIO_MATRIX_CONST_ZERO_INPUT;
    if (isInvalidGpioPin || signal_idx > 255) return ESP_ERR_INVALID_ARG;

    if (gpio_pin <= 48)
    {
        PIN_FUNC_SELECT(GPIO_PIN_MUX_REG[gpio_pin], PIN_FUNC_GPIO);
        gpio_set_direction((gpio_num_t)gpio_pin, GPIO_MODE_INPUT_OUTPUT);
        gpio_set_pull_mode((gpio_num_t)gpio_pin, GPIO_FLOATING);
    }
    
    gpio_matrix_out(gpio_pin, signal_idx, inverted, false);

    return ESP_OK;
}

esp_err_t route_output_signal_to_input_signal(uint32_t gpio_pin, uint32_t signal_idx_out, uint32_t signal_idx_in, bool inverted)
{
    if (gpio_pin > 48 || signal_idx_out > 255 || signal_idx_in > 255) return ESP_ERR_INVALID_ARG;

    if (gpio_pin <= 48)
    {
        PIN_FUNC_SELECT(GPIO_PIN_MUX_REG[gpio_pin], PIN_FUNC_GPIO);
        gpio_set_direction((gpio_num_t)gpio_pin, GPIO_MODE_INPUT_OUTPUT);
        gpio_set_pull_mode((gpio_num_t)gpio_pin, GPIO_FLOATING);
    }
    
    gpio_matrix_out(gpio_pin, signal_idx_out, inverted, false);
    gpio_matrix_in(gpio_pin, signal_idx_in, inverted);

    return ESP_OK;
}

esp_err_t set_input_to_constant_high(uint32_t signal_idx)
{
    return route_gpio_in_to_signal(GPIO_MATRIX_CONST_ONE_INPUT, signal_idx, false);
}

esp_err_t set_input_to_constant_low(uint32_t signal_idx)
{
    return route_gpio_in_to_signal(GPIO_MATRIX_CONST_ZERO_INPUT, signal_idx, false);
}

void get_conv_mode(const cam_data_conv_mode_t mode, volatile lcd_cam_cam_rgb_yuv_reg_t* config)
{
    switch (mode)
    {
        case CAM_DATA_CONV_MODE_RGB565_YUV422:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 0;
            config->cam_conv_yuv_mode = 3;
            break;
        case CAM_DATA_CONV_MODE_RGB565_YUV420:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 1;
            config->cam_conv_yuv_mode = 3;
            break;
        case CAM_DATA_CONV_MODE_RGB565_YUV411:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 2;
            config->cam_conv_yuv_mode = 3;
            break;
        case CAM_DATA_CONV_MODE_YUV422_RGB565:
            config->cam_conv_trans_mode = 0;
            config->cam_conv_yuv2yuv_mode = 0;
            config->cam_conv_yuv_mode = 3;
            break;
        case CAM_DATA_CONV_MODE_YUV420_RGB565:
            config->cam_conv_trans_mode = 0;
            config->cam_conv_yuv2yuv_mode = 1;
            config->cam_conv_yuv_mode = 3;
            break;
        case CAM_DATA_CONV_MODE_YUV411_RGB565:
            config->cam_conv_trans_mode = 0;
            config->cam_conv_yuv2yuv_mode = 2;
            config->cam_conv_yuv_mode = 3;
            break;
        case CAM_DATA_CONV_MODE_YUV422_YUV420:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 0;
            config->cam_conv_yuv_mode = 1;
            break;
        case CAM_DATA_CONV_MODE_YUV422_YUV411:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 0;
            config->cam_conv_yuv_mode = 2;
            break;
        case CAM_DATA_CONV_MODE_YUV420_YUV422:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 1;
            config->cam_conv_yuv_mode = 0;
            break;
        case CAM_DATA_CONV_MODE_YUV420_YUV411:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 1;
            config->cam_conv_yuv_mode = 2;
            break;
        case CAM_DATA_CONV_MODE_YUV411_YUV422:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 2;
            config->cam_conv_yuv_mode = 0;
            break;
        case CAM_DATA_CONV_MODE_YUV411_YUV420:
            config->cam_conv_trans_mode = 1;
            config->cam_conv_yuv2yuv_mode = 2;
            config->cam_conv_yuv_mode = 1;
            break;    
    }
}