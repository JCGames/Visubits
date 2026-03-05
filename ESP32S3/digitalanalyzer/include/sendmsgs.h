#ifndef SEND_MSGS_H
#define SEND_MSGS_H

#include <string.h>
#include <stdint.h>
#include <driver/uart.h>

#define MSG_BYTE 0b11000011

void send_msg(const char* msg);
int send_msg_fmt(const char* fmt, ...);

#endif