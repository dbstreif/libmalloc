#include <stddef.h>
#include "malloc.h"
#include "alloc_helpers.h"

// Malloc you know and love
void *malloc(size_t size) {
    void *user_address = master_alloc(size);

    printb(1, user_address, size, 0);
    return user_address;
}


// Calloc you know and love
void *calloc(size_t nmemb, size_t size) {
    void *user_address = master_alloc(nmemb * size);

    printb(2, user_address, size, nmemb);
    return user_address;
}


// Realloc you know and love
void *realloc(void *ptr, size_t size) {
    void *user_address = master_realloc(ptr, size);

    printb(3, user_address, size, 0);
    return user_address;
}


// Free you know and love
void free(void *ptr) {
    if (ptr == NULL) {
        return;
    }

    master_free(ptr);
    printb(4, ptr, 0, 0);
}
