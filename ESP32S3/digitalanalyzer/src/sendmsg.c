#include "../include/sendmsgs.h"

void send_msg(const char* msg)
{
    int len = strlen(msg) + 1;
    uint8_t* output = (uint8_t*)malloc(strlen(msg) + 1);

    for (int i = 0; i < len - 1; ++i)
    {
        output[i] = msg[i];
    }

    output[len - 1] = '\0';

    uint8_t msgByte[1] = { MSG_BYTE };
    uart_write_bytes(UART_NUM_0, msgByte, sizeof(msgByte));
    uart_write_bytes(UART_NUM_0, output, len);

    free(output);
}

int send_msg_fmt(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int needed = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);

    if (needed < 0)
    {
        return needed;
    }

    size_t buffer_size = (size_t)needed + 1;
    char* buffer = (char*)malloc(buffer_size);

    if (buffer == NULL)
    {
        // allocation failed
        return -1;
    }

    va_start(ap, fmt);
    int written = vsnprintf(buffer, buffer_size, fmt, ap);
    va_end(ap);

    send_msg(buffer);

    free(buffer);
    return written;
}