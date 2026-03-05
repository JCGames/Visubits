#ifndef CAM_H
#define CAM_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <esp_intr_types.h>
#include <hal/dma_types.h>

#define CAM_DATA_CONV_CONFIG_DEFAULT { .data_conv = CAM_DATA_CONV_BYPASS }

/// @brief Use CAM_CLK_DISABLED if in slave mode.
typedef enum 
{
    CAM_CLK_DISABLED = 0,
    /// @brief 40 MHz clock
    CAM_CLK_XTAL_CLK = 1,
    /// @brief 240 MHz clock
    CAM_CLK_PLL_D2_CLK = 2,
    /// @brief 160 MHz clock
    CAM_CLK_PLL_F160M_CLK = 3
} cam_clk_t;

typedef enum
{
    CAM_MODE_MASTER = 0,
    CAM_MODE_SLAVE = 1,
    /// @brief The camera master clock is routed into the pixel clock.
    CAM_MODE_SELF_HOSTED = 2
} cam_mode_t;

typedef enum
{
    CAM_WIDTH_8_BIT = 0,
    CAM_WIDTH_16_BIT = 1
} cam_width_t;

typedef enum
{
    CAM_BIT_ORDER_MSB_TO_LSB = 0,
    CAM_BIT_ORDER_LSB_TO_MSB = 1
} cam_bit_order_t;

/// @brief Only valid in 16 bit mode
typedef enum
{
    CAM_BYTE_ORDER_DEFAULT = 0,
    CAM_BYTE_ORDER_INVERT = 1
} cam_byte_order_t;

typedef enum 
{
    CAM_DATA_CONV_BYPASS = 0,
    CAM_DATA_CONV_YUV_TO_RGB = 1,
} cam_data_conv_t;

typedef enum
{
    CAM_DATA_CONV_STD_BT601 = 0,
    CAM_DATA_CONV_STD_BT709 = 1,
} cam_data_conv_std_t;

typedef enum 
{
    CAM_DATA_CONV_MODE_RGB565_YUV422 = 0,
    CAM_DATA_CONV_MODE_RGB565_YUV420 = 1,
    CAM_DATA_CONV_MODE_RGB565_YUV411 = 2,
    CAM_DATA_CONV_MODE_YUV422_RGB565 = 3,
    CAM_DATA_CONV_MODE_YUV420_RGB565 = 4,
    CAM_DATA_CONV_MODE_YUV411_RGB565 = 5,
    CAM_DATA_CONV_MODE_YUV422_YUV420 = 6,
    CAM_DATA_CONV_MODE_YUV422_YUV411 = 7,
    CAM_DATA_CONV_MODE_YUV420_YUV422 = 8,
    CAM_DATA_CONV_MODE_YUV420_YUV411 = 9,
    CAM_DATA_CONV_MODE_YUV411_YUV422 = 10,
    CAM_DATA_CONV_MODE_YUV411_YUV420 = 11
} cam_data_conv_mode_t;

typedef struct
{
    cam_data_conv_t data_conv;
    cam_data_conv_std_t data_conv_std;
    cam_data_conv_mode_t data_conv_mode;
} cam_data_conv_config_t;

typedef struct
{
    uint32_t data_in0_gpio_pin;
    uint32_t data_in1_gpio_pin;
    uint32_t data_in2_gpio_pin;
    uint32_t data_in3_gpio_pin;
    uint32_t data_in4_gpio_pin;
    uint32_t data_in5_gpio_pin;
    uint32_t data_in6_gpio_pin;
    uint32_t data_in7_gpio_pin;
    
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in8_gpio_pin;
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in9_gpio_pin;
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in10_gpio_pin;
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in11_gpio_pin;
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in12_gpio_pin;
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in13_gpio_pin;
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in14_gpio_pin;
    /// @brief Not necessary when in 8 bit mode.
    uint32_t data_in15_gpio_pin;

    /// @brief Not necessary when in self hosted mode.
    uint32_t pclk_gpio_pin;
    uint32_t clk_gpio_pin;
    /// @brief Not necessary when in self hosted mode.
    uint32_t h_enable_gpio_pin;
    /// @brief Not necessary when in self hosted mode.
    uint32_t h_sync_gpio_pin;
    /// @brief Not necessary when in self hosted mode.
    uint32_t v_sync_gpio_pin;
} cam_gpio_pin_map_t;

typedef struct
{
    cam_mode_t mode;
    /// @brief Only applicable in Master mode.
    cam_clk_t clock;
    cam_width_t width;
    cam_bit_order_t bit_order;
    cam_byte_order_t byte_order;
    cam_data_conv_config_t data_conv_config;
    cam_gpio_pin_map_t gpio_pin_map;
    /// @brief This will be set based on the chosen clock. Make sure the chosen clock can handle your clock speed.
    uint32_t desired_clock_speed_hz;
    intr_handler_t data_received_intr;
    struct {
        /// @brief Max is 4092.
        uint32_t node_buffer_size;
        /// @brief Max is 117 for internal ram.
        uint32_t node_count;
    } dma;
} cam_config_t;

void cam_config(cam_config_t* config);
void cam_acquire();

int cam_dma_get_chan_from_arg(void* arg);
bool cam_dma_is_eof(int channel);
uint32_t cam_dma_get_address(int channel);
dma_descriptor_t* cam_dma_get_dma_descriptor(uint32_t address);
// uint32_t cam_dma_get_descriptor_count();
uint32_t cam_dma_get_buffer_size();
// dma_descriptor_t* cam_dma_get_descriptors();
void cam_dma_reset_intr(int channel);

#endif