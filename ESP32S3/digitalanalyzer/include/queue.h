#ifndef MYQUEUE_H
#define MYQUEUE_H

#include <stdlib.h>
#include <stdio.h>

typedef struct
{
    void** items;
    unsigned int size;
    unsigned int length;
} queue_t;

void queue_init(queue_t* queue, int size, int item_size);
int queue_enqueue(queue_t* queue, void* item);
void* queue_dequeue(queue_t* queue);

#endif