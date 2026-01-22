#ifndef ALLOC_HELPERS_H
#define ALLOC_HELPERS_H

#include <stddef.h>

#define ALLOC_SIZE (64 * 1024)
#define PAGE_SIZE (4 * 1024)
#define BYTE_ALIGN 16
#define MIN_SPLIT (sizeof(Header) + BYTE_ALIGN)
#define HARD_CAP (1ULL << 30)

// Header structure for alloced regions
// Note: We can assume byte alignment
typedef struct Header {
    size_t size;  // Alloced data size
    int free;  // Is this chunk free?
    void *user_addr;  // Address to return to caller
    struct Header *next;  // Next Chunk
} Header;


int printb(int caller, int *ptr, size_t size, size_t nmemb);
void *master_realloc(void *ptr, size_t size);
void *master_alloc(size_t size);
void master_free(void *ptr);


#endif  // !ALLOC_HELPERS_H
