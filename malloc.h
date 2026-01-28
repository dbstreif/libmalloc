#ifndef MALLOC_H
#define MALLOC_H

#include <stddef.h>
#include <stdint.h>
#include <sys/cdefs.h>

#define ALLOC_SIZE (64 * 1024)
#define PAGE_SIZE (4 * 1024)
#define BYTE_ALIGN 16
#define MIN_SPLIT (sizeof(Header) + BYTE_ALIGN)
#define HARD_CAP (1ULL << 30)
#define HDR_MAGIC 0xC0FFEE42u


// Header structure for alloced regions
// Note: We can assume byte alignment
typedef struct Header {
    uint32_t magic;
    size_t size;  // Alloced data size
    int free;  // Is this chunk free?
    void *user_addr;  // Address to return to caller
    struct Header *next;  // Next Chunk
} __attribute__((aligned(BYTE_ALIGN)))Header;  // Ensure 16B alignment


void *malloc(size_t size);
void *calloc(size_t nmemb, size_t size);
void *realloc(void *ptr, size_t size);
void free(void *ptr);


#endif  // !MALLOC_H
