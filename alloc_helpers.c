#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include "alloc_helpers.h"

int DEBUG_MALLOC;
int inited = 0;

// Second-to-last and last headers
struct Lasts {
    Header *slast;
    Header *last;
};

// Keeps track of all heads
static Header *head_list = NULL;

// Forward declare printd
static int printd(const char *format, ...);


// Rounds to nearest byte aligned region and returns its size
static inline size_t align_up(size_t n) {
    return (n + (BYTE_ALIGN - 1)) & ~(BYTE_ALIGN - 1);
}


// Initializes the lib's environment
static void init_environ(void) {
    char *env_p = getenv("DEBUG_MALLOC");

    if (env_p) {
        DEBUG_MALLOC = atoi(env_p);
    } else {
        DEBUG_MALLOC = 0;
    }

    inited = 1;
}


// Allocs a new ALLOC_SIZE space by calling sbrk()
static void *alloc_new(size_t alloc_size) {
    void *cur = sbrk(alloc_size);
    if (cur == (void *)-1) {
        errno = ENOMEM;
        return NULL;
    }
    cur = sbrk(0);
    printd("alloc_new: Moved sbrk to %p\n", (void *)cur);
    return cur;
}


// Builds a new chunk
static Header *build_chunk(void *head, size_t req) {
    Header *h = head;
    size_t hdr = sizeof(Header);
    size_t al = req;
    h->next = NULL;
    h->size = al;
    h->free = 1;
    h->user_addr = (Header *)((char *)h + hdr);
    printd("build_chunk: Built chunk %p with start address %p\n", (void *)h, h->user_addr);

    return h;
}


// Finds the Header pointer for which the real chunk region begins
static Header *find_begin_chunk(void *ptr) {
    Header *found = NULL;

    Header *prev = head_list;
    Header *cur = head_list->next;

    // We cast to uintptr_t because range checks are not safe on void pointers
    uintptr_t comp_ptr = (uintptr_t)ptr;

    // Check to see if the ptr lies between two blocks
    while (cur != NULL) {
        if (comp_ptr >= (uintptr_t)prev->user_addr && comp_ptr < (uintptr_t)cur) {
            found = prev;
            break;
        }

        prev = cur;
        cur = cur->next;
    }

    // If cur == NULL, check to see if the ptr lies somewhere in the last
    // block, if so, return the prev header addr
    if (cur == NULL) {
        uintptr_t end_addr = (uintptr_t)((char *)prev->user_addr + prev->size);
        if (comp_ptr <= end_addr && comp_ptr >= (uintptr_t)prev->user_addr) found = prev;
    }

    printd("find_begin_chunk: Found starting header %p for given ptr %p\n", (void *)found, ptr);

    return found;
}


// Finds the void pointer for which the next head should occupy 
static void *find_split_addr(Header *head) {
    void *split_addr = (void *)((char *)head->user_addr + head->size);
    return split_addr;
}


// Splits a chunk into two, dividing the region to be used for other allocs
static Header *split(Header *head, size_t size) {
    // Calculate new and previous chunk sizes
    size_t prev_chunk_size = head->size;
    size_t next_chunk_size = prev_chunk_size - size;

    // Build new chunk
    head->size = size;
    void *split_addr = find_split_addr(head);
    Header *next = build_chunk(split_addr, next_chunk_size - sizeof(Header));

    // Insert new head between next and head
    Header *tmp = head->next;
    head->next = next;
    next->next = tmp;

    printd("split: Split head %p with size %zu\n", (void *)head, head->size);

    return next;
}


// Returns the second-to-last and last head
static struct Lasts find_lasts() {
    Header *prevprev = NULL;
    Header *prev = NULL;
    Header *cur = head_list;

    while (cur != NULL) {
        prevprev = prev;
        prev = cur;
        cur = cur->next;
    }

    struct Lasts lasts = { prevprev, prev };
    return lasts;
}


// Returns memory to OS if last chunk is free and greater or equal to ALLOC_SIZE / 2
static void return_to_papa() {
    struct Lasts lasts = find_lasts();
    Header *slast = lasts.slast;
    Header *last = lasts.last;
    size_t last_size = last->size;
    uintptr_t ptr = (uintptr_t)last;
    int res = 1;

    if (last->free && slast != NULL && last_size >= PAGE_SIZE) {
        res = brk((void *)last);
        // Sever the last head!
        slast->next = NULL;
    }

    if (last->free && slast == NULL) {
        res = brk((void *)last);
        head_list = NULL;
    }

    if (res == 0) printd("return_to_papa: Set brk to %p, returned %zu bytes back to papa Operating System\n", ptr, last_size);
    if (res == -1) printd("return_to_papa: Attempted to set brk to %p, but failed to return %zu bytes back to papa Operating System\n", ptr, last_size);
    if (res == 1) printd("return_to_papa: Nothing to return...\n", ptr, last_size);
}


// Merges adjacent free chunks
// a: Chunk to be merged into
// b: Chunk to be merged
static Header *merge(Header *a, Header *b) {
    if (a == NULL || b == NULL) {
        return NULL;
    }

    // Calculate new chunk size
    size_t new_chunk_size = a->size + b->size;

    if (a->next == b) {
        a->size = new_chunk_size; 
        a->next = b->next;
    } else {
        return NULL;
    }

    printd("merge: Merged chunks %p and %p for total size of %zu\n", (void *)a, (void *)b, new_chunk_size);

    return a;
}

// TODO: Change to coalesce globally
// Why? Because with a SLL head_list, worst case local coalesce is O(n^2) while a global coalesce is always O(n)
// Ex.
/*
(gdb) walk
Header 0x55555555a000 user_addr=0x55555555a020 size=320 free=1 next=0x55555555a180
Header 0x55555555a180 user_addr=0x55555555a1a0 size=1008 free=0 next=0x55555555a590
Header 0x55555555a590 user_addr=0x55555555a5b0 size=81920 free=0 next=(nil)
(gdb) n
find_begin_chunk: Found starting header 0x55555555a590 for given ptr 0x55555555a5b0
coalesce: Coalesced 0 chunks
MALLOC: free(0x55555555a5b0)
67          free(a3);
(gdb) n
find_begin_chunk: Found starting header 0x55555555a180 for given ptr 0x55555555a1a0
merge: Merged chunks 0x55555555a000 and 0x55555555a180 for total size of 1328
merge: Merged chunks 0x55555555a180 and 0x55555555a590 for total size of 82928
coalesce: Coalesced 2 chunks
return_to_papa: Set brk to 0x55555555a590, returned 81920 bytes back to papa Operating System
MALLOC: free(0x55555555a1a0)
69          return 0;
(gdb) walk
Header 0x55555555a000 user_addr=0x55555555a020 size=1328 free=1 next=(nil)
(gdb) n
70      }
(gdb) n
__libc_start_call_main (main=main@entry=0x555555555249 <main>, argc=argc@entry=1, argv=argv@entry=0x7fffffffdd68) at ../sysdeps/nptl/libc_start_call_main.h:74
74      ../sysdeps/nptl/libc_start_call_main.h: No such file or directory.
(gdb) walk
Header 0x55555555a000 user_addr=0x55555555a020 size=1328 free=1 next=(nil)
(gdb) 
*/
// Coalesce across entire head_list
static int coalesce() {
    Header *prev = NULL;
    Header *cur = head_list;

    int merge_count = 0;

    while (cur != NULL) {
        if (prev != NULL && prev->free && cur->free) {
            merge(prev, cur);
            merge_count++;
            cur = prev->next;
            continue;
        }

        prev = cur;
        cur = cur->next;
    }

    printd("coalesce: Coalesced %d chunks\n", merge_count);
    return merge_count;
}


// Copy mem from src to dest
static void *copy(Header *head, size_t size) {
    void *ptr = master_alloc(size);
    void *dest = memcpy(ptr, head->user_addr, head->size);
    printd("copy: Copied src %p to dest %p with source size %zu and dest size %zu\n", ptr, dest, head->size, size);
    return dest;
}


// Reads 200B of debug data and writes to stdout
static int printd(const char *format, ...) {
    if (DEBUG_MALLOC != 2) return -2;

    char strbuf[400];
    strbuf[399] = '\0';
    int res = 0;
    va_list ap;

    va_start(ap, format);
    res = vsnprintf(strbuf, sizeof(strbuf) - 1, format, ap);
    va_end(ap);

    if (res >= 0) {
        write(2, strbuf, res);
    } else {
        return res;
    }

    return 0;
}


// No-heap print
// MALLOC: malloc(%d) => (ptr=%p, size=%d)
// MALLOC: calloc(%d,%d) => (ptr=%p, size=%d)
// MALLOC: realloc(%p,%d) => (ptr=%p, size=%d)
// MALLOC: free(%p)
int printb(int caller, int *ptr, size_t size, size_t nmemb) {
    // No-op if DEBUG_MALLOC not set
    if (!DEBUG_MALLOC) {
        return -2;
    }

    ptr = (void *)ptr;

    char strbuf[100];
    strbuf[99] = '\0';
    int res = 0;

    switch (caller) {
    case 1:
        res = snprintf(strbuf, 99, "MALLOC: malloc(%ld) => (ptr=%p, size=%ld)\n",
                     size, ptr, size);
      break;
    case 2:
        res = snprintf(strbuf, 99,
                     "MALLOC: calloc(%ld, %ld) => (ptr=%p, size=%ld)\n", nmemb,
                     size, ptr, size * nmemb);
      break;
    case 3:
        res = snprintf(strbuf, 99,
                     "MALLOC: realloc(%p, %ld) => (ptr=%p, size=%ld)\n", ptr,
                     size, ptr, size);
      break;
    case 4:
        res = snprintf(strbuf, 99, "MALLOC: free(%p)\n", ptr);
        break;
    default:
        res = -3;
        break;
    }

    if (res >= 0) {
        write(2, strbuf, res);
    } else {
        return res;
    }

    return 0;
}


// Master reallocation function
void *master_realloc(void *ptr, size_t size) {
    if (ptr == NULL) return NULL;

    if (size == 0) {
        master_free(ptr);
        return NULL;
    }

    // Operate under assumption that size is aligned
    size = align_up(size);

    Header *found = find_begin_chunk(ptr);
    if (found == NULL) return NULL;

    // Attempt in-place expansion first
    // No backward expansion because the complexity isn't worth the extra space acquisition
    // Backward expansion also requires copying so it isn't any more efficient
    if (size > found->size) {
        // Expand forward
        Header *res = found;
        while (res != NULL && found->size < size) {
            if (found->next->free) {
                res = merge(found, found->next);
            } else {
                res = NULL;
            }
        }
    }

    // Do copy if expansion failed to acquire size
    if (size > found->size) {
        void *dest = copy(found, size);
        found->free = 1;
        return dest;
    }

    // Split if MIN_SPLIT condition met
    if (found->size - size >= MIN_SPLIT) split(found, size);
    return found->user_addr;
}


// Marks a block as free use and coalesces nearby blocks
void master_free(void *ptr) {
    Header *found = find_begin_chunk(ptr);

    // If the returned found header is NULL, just do nothing because free causes
    // undefined behavior when passed undefined parameters
    if (found == NULL) return;

    if (found->free) {
        printd("master_free: Panic!!!: Chunk %p is already free! Undefined behavior!\n", (void *)found);
    }

    found->free = 1;
    coalesce();
    return_to_papa();
}


// Master allocation function
void *master_alloc(size_t size) {
    // Initialize environment and heap region
    if (!inited) {
        init_environ();

        // Start region
        void *begin = sbrk(0);
        void *res = alloc_new(ALLOC_SIZE);
        if (res == NULL) return NULL;

        // Init first chunk
        Header *head = build_chunk(begin, ALLOC_SIZE - sizeof(Header));
        head_list = head;
    }

    // If size == 0, return NULL
    // HARD_CAP defines the maximum possible large chunk size
    if (size == 0) return NULL;
    if (size > HARD_CAP) return NULL;

    // Operate under assumption that user passed size is byte aligned
    size = align_up(size);

    // address to give the user for alloc
    void *user_address = NULL;

    // Init cur and prev for LL iteration
    Header *prev = NULL;
    Header *cur = head_list;

    // Iterate through the linked list to find a suitable sized chunk
    while (cur != NULL) {
        // Chunk found so alloc there
        if (cur->free && (size <= cur->size)) {
            cur->free = 0;
            // If the chunk is larger than the min split threshold, split the chunk into two
            if (cur->size - size >= MIN_SPLIT) {
                split(cur, size);
            }
            user_address = cur->user_addr;
            printd("master_alloc: Found existing chunk to alloc %p with size "
                   "%zu...",
                   (void *)cur, cur->size);
            break;
        }
        prev = cur;
        cur = cur->next;
    }

    // No chunk found, allocate a new region or extend a chunk
    if (cur == NULL) {
        printd("master_alloc: No existing chunk found, trying new alloc\n");
        Header *head;
        
        // If the previous chunk is free, extend it
        // else, create a new chunk
        if (prev->free) {
            size_t chunk_delta = size - prev->size;
            size_t new_size = prev->size + chunk_delta;

            // Alloc only chunk_delta
            void *res = alloc_new(chunk_delta);
            if (res == NULL) return NULL;

            // Update head_list
            prev->size = new_size;
            prev->free = 0;
            head = prev;
            printd("master_alloc: Found free chunk %p with size %zu...", (void *)head, head->size);
        } else if (!prev->free && size > ALLOC_SIZE - sizeof(Header)) {
            size_t alloc_size = size + sizeof(Header);
            void *res = alloc_new(alloc_size);
            if (res == NULL) return NULL;

            // Create the required chunk
            void *build_addr = (void *)((char *)prev->user_addr + prev->size);
            head = build_chunk(build_addr, size);
            head->free = 0;

            // Update head_list
            prev->next = head;
            printd("master_alloc: Created large chunk %p with size %zu...", (void *)head, head->size);
        } else {
            void *res = alloc_new(ALLOC_SIZE);
            if (res == NULL) return NULL;

            // Create the required chunk
            void *build_addr = (void *)((char *)prev->user_addr + prev->size);
            head = build_chunk(build_addr, ALLOC_SIZE - sizeof(Header));
            head->free = 1;

            // Update head_list
            prev->next = head;

            printd("master_alloc: Created chunk %p with size %zu...", (void *)head, head->size);

            // If the chunk is larger than the min split threshold, split the
            // chunk into two
            if (head->size - size >= MIN_SPLIT) {
                split(head, size);
                head->free = 0;
            }
        }

        user_address = head->user_addr;
    }

    return user_address;
}
