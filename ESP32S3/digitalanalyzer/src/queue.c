#include "../include/queue.h"

void queue_init(queue_t* queue, int size, int item_size)
{
    queue->items = (void**)malloc(size * item_size);
    queue->length = 0;
    queue->size = size;
}

int queue_enqueue(queue_t* queue, void* item)
{
    if (queue->length >= queue->size) return -1;

    queue->items[queue->length] = item;
    ++queue->length;

    return 0;
}

void* queue_dequeue(queue_t* queue)
{
    if (queue->length <= 0) return NULL;

    for (int i = 1; i < queue->length; ++i)
    {
        queue->items[i - 1] = queue->items[i];
    }

    --queue->length;

    return queue->items[0];
}