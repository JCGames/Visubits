#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_log.h>
#include <stdio.h>

#include "../include/cam.h"
#include "../include/helpers.h"
#include "../include/panic.h"
#include "../include/queue.h"
#include "../include/sendmsgs.h"

#define LED_PIN GPIO_NUM_46

// receive from PC
#define PING_BYTE 0
#define ACQUIRE_BYTE 0b00000001
#define FREQ_REQUEST_BYTE 0b00000010 // followed by 4 bytes
#define SAMPLE_REQUEST_BYTE 0b00000011 // followed by 2 bytes
#define UPDATE_CONFIGURATION_BYTE 0b00000100

// send to PC
#define ACK_BYTE 0b11000001
#define EOF_BYTE 0b11000000
#define ERR_BYTE 0b11000010

#define SAMPLE_RATE_DEFAULT 160000
#define SAMPLES_DEFAULT 1024
#define BAUD_RATE 921600
#define DESCRIPTORS_MAX 117
#define DESCRIPTOR_BUFFER_MAX 4092
#define SAMPLE_RATE_MIN 160000
#define SAMPLE_RATE_MAX 40000000

queue_t queue;
portMUX_TYPE my_spinlock = portMUX_INITIALIZER_UNLOCKED;
volatile bool is_acquiring = false;
volatile bool should_send_eof = false;

// config settings
uint32_t sample_rate = SAMPLE_RATE_DEFAULT;
uint16_t samples = SAMPLES_DEFAULT;

bool has_camera_been_configured = false;

void init_uart();
void update_cam_config();
void send_byte(uint8_t b);
void send_bytes(uint8_t* arr, int count);
void led_blink();

void app_main()
{
    gpio_config_t gpioc = {
        .pin_bit_mask = (1ULL << LED_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&gpioc);

    init_uart();

    while (true)
    {
        // read data from PC
        uint8_t buffer[1];
        int len = uart_read_bytes(UART_NUM_0, buffer, 1, pdMS_TO_TICKS(100));
        
        // if data was read then we must have received a command
        if (len > 0)
        {
            if (buffer[0] == PING_BYTE)
            {
                send_byte(ACK_BYTE);
                led_blink();

                send_msg("Hi user, I am ready at your command.");
            }
            else if (buffer[0] == ACQUIRE_BYTE && !is_acquiring)
            {
                is_acquiring = true;
                cam_acquire();
                send_byte(ACK_BYTE);

                send_msg("Acquiring.");
            }
            else if (buffer[0] == FREQ_REQUEST_BYTE)
            {
                uint8_t buffer1[4];
                int len1 = uart_read_bytes(UART_NUM_0, buffer1, 4, pdMS_TO_TICKS(1000));

                if (len1 < 4)
                {
                    send_msg("Didn't receive enough data to configure the sample rate.");
                    send_byte(ERR_BYTE);
                    continue;
                }

                sample_rate = ((uint32_t)buffer1[3] << 24) 
                    | ((uint32_t)buffer1[2] << 16) 
                    | ((uint32_t)buffer1[1] << 8)
                    | buffer1[0];
                send_byte(ACK_BYTE);

                send_msg_fmt("Updated sample rate to %u.", sample_rate);
            }
            else if (buffer[0] == SAMPLE_REQUEST_BYTE)
            {
                uint8_t buffer1[2];
                int len1 = uart_read_bytes(UART_NUM_0, buffer1, 2, pdMS_TO_TICKS(1000));

                if (len1 < 2)
                {
                    send_msg("Didn't receive enough data to configure the samples size.");
                    send_byte(ERR_BYTE);
                    continue;
                }

                samples = ((uint16_t)buffer1[1] << 8) | buffer1[0];
                send_byte(ACK_BYTE);

                send_msg_fmt("Updated samples size to %u.", samples);
            }
            else if (buffer[0] == UPDATE_CONFIGURATION_BYTE)
            {
                update_cam_config();
                send_byte(ACK_BYTE);
            }
        }
        // error occured
        else if (len == -1)
        {
            send_msg("An error occured reading from the user.");
            send_byte(ERR_BYTE);
        }

        if (should_send_eof && queue.length == 0)
        {
            send_byte(EOF_BYTE);
            should_send_eof = false;
        }

        if (has_camera_been_configured && queue.length > 0)
        {
            portENTER_CRITICAL(&my_spinlock);
            uint16_t* buffer = (uint16_t*)queue_dequeue(&queue);
            portEXIT_CRITICAL(&my_spinlock);

            for (int i = 0; i < cam_dma_get_buffer_size(); ++i)
            {
                uint8_t first = (buffer[i] >> 10) & 0b00111111;
                uint8_t second = ((buffer[i] >> 4) & 0b00111111) | 0b01000000;
                uint8_t third = (buffer[i] & 0b00001111) | 0b10000000;
                uint8_t bytes[3] = { first, second, third };
                uart_write_bytes(UART_NUM_0, (const char*)bytes, 3);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

void init_uart()
{
    uart_config_t uart_config = {
        .baud_rate = BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };

    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 4096, 4096, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_0, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_0, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    uart_flush_input(UART_NUM_0);
}

static void IRAM_ATTR data_received_intr(void* arg)
{
    int channel = cam_dma_get_chan_from_arg(arg);
    if (cam_dma_is_eof(channel))
    {
        dma_descriptor_t* descriptor = cam_dma_get_dma_descriptor(cam_dma_get_address(channel));
        if (descriptor->next != NULL)
        {
            portENTER_CRITICAL(&my_spinlock);
            queue_enqueue(&queue, (uint16_t*)(descriptor->buffer));
            portEXIT_CRITICAL(&my_spinlock);
        }       
        else
        {
            // we've stopped acquiring
            is_acquiring = false;
            should_send_eof = true;
        } 
    }
    cam_dma_reset_intr(channel);
}

void update_cam_config()
{
    if (!has_camera_been_configured)
    {
        queue_init(&queue, DESCRIPTORS_MAX, sizeof(uint16_t*));
        has_camera_been_configured = true;
    }
    
    if (sample_rate < SAMPLE_RATE_MIN || sample_rate > SAMPLE_RATE_MAX)
    {
        send_msg("The sample rate is not valid. Aborting cam configuration.");
        send_byte(ERR_BYTE);
        return;
    }

    uint32_t node_count;
    uint32_t node_buffer_size;

    if (samples <= DESCRIPTOR_BUFFER_MAX)
    {
        node_count = 2;
        node_buffer_size = samples;
    }
    else
    {
        int x = samples / DESCRIPTOR_BUFFER_MAX;

        if (x + 1 > DESCRIPTORS_MAX)
        {
            send_msg("The samples size is not valid. Aborting cam configuration.");
            send_byte(ERR_BYTE);
            return;
        }

        node_count = x + 1;
        node_buffer_size = DESCRIPTOR_BUFFER_MAX;
    }

    cam_config_t config = {
        .bit_order = CAM_BIT_ORDER_LSB_TO_MSB,
        .byte_order = CAM_BYTE_ORDER_DEFAULT,
        .clock = CAM_CLK_PLL_F160M_CLK,
        .data_conv_config = CAM_DATA_CONV_CONFIG_DEFAULT,
        .mode = CAM_MODE_SELF_HOSTED,
        .width = CAM_WIDTH_16_BIT,
        .gpio_pin_map = {
            .data_in0_gpio_pin = GPIO_NUM_1,
            .data_in1_gpio_pin = GPIO_NUM_2,
            .data_in2_gpio_pin = GPIO_NUM_4,
            .data_in3_gpio_pin = GPIO_NUM_5,
            .data_in4_gpio_pin = GPIO_NUM_6,
            .data_in5_gpio_pin = GPIO_NUM_7,
            .data_in6_gpio_pin = GPIO_NUM_8,
            .data_in7_gpio_pin = GPIO_NUM_9,

            .data_in8_gpio_pin = GPIO_NUM_10,
            .data_in9_gpio_pin = GPIO_NUM_11,
            .data_in10_gpio_pin = GPIO_NUM_12,
            .data_in11_gpio_pin = GPIO_NUM_13,
            .data_in12_gpio_pin = GPIO_NUM_14,
            .data_in13_gpio_pin = GPIO_NUM_15,
            .data_in14_gpio_pin = GPIO_NUM_16,
            .data_in15_gpio_pin = GPIO_NUM_17,

            .clk_gpio_pin = GPIO_NUM_40
        },
        .desired_clock_speed_hz = sample_rate,
        .data_received_intr = data_received_intr,
        .dma = {
            .node_buffer_size = node_buffer_size,
            .node_count = node_count
        }
    };
    cam_config(&config);

    send_msg("Updated cam configuration.");
}

void send_byte(uint8_t b)
{
    uint8_t arr[1] = { b };
    uart_write_bytes(UART_NUM_0, arr, 1);
}

void send_bytes(uint8_t* arr, int count)
{
    uart_write_bytes(UART_NUM_0, arr, count);
}

void led_blink()
{
    gpio_set_level(LED_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(LED_PIN, 0);
}