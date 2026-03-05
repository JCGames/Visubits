#ifndef PANIC_H
#define PANIC_H

#include "sendmsgs.h"

#define PANIC(_tag, _fmt, ...) \
    do \
    { \
        send_msg_fmt(_fmt, ##__VA_ARGS__); \
        abort(); \
    } while (0)

#endif