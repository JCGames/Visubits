#ifndef HELPERS_H
#define HELPERS_H

int helpers_get_bits_str(unsigned int num, char* arr, unsigned int length)
{
    if (length < 17) return -1;

    for (int i = 0; i < 16; ++i)
    {
        arr[15 - i] = (num & 1U) ? '1' : '0';
        num >>= 1;
    }
    arr[length - 1] = '\0';

    return 0;
} 

#endif