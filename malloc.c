#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include "malloc.h"

int DEBUG_MALLOC;
int inited = 0;

// Second-to-last and last headers
struct Lasts {
    Header *slast;
    Header *last;
};

// Keeps track of all heads
static Header *head_list = NULL;

// Forward declarations
static int printd(const char *format, ...);
static void *master_alloc(size_t size);
static void *master_realloc(void *ptr, size_t size);
static void master_free(void *ptr);


// Rounds to nearest byte aligned region and returns its size
static inline size_t align_up(size_t n) {
    return (n + (BYTE_ALIGN - 1)) & ~(BYTE_ALIGN - 1);
}


// Rounds down to nearest byte aligned region and returns its size
static inline size_t align_down(size_t n) {
    return n & ~(BYTE_ALIGN - 1);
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
    if (alloc_size > INTPTR_MAX) {
        return NULL;
    }
    intptr_t inc = (intptr_t)alloc_size;

    void *old = sbrk(0);
    void *res = sbrk(inc);
    if (res == (void *)-1) {
        errno = ENOMEM;
        return NULL;
    }

    void *now = sbrk(0);
    printd("alloc_new: inc=%ld old=%p now=%p delta=%ld\n",
           (long)inc, old, now, (long)((char*)now - (char*)old));
    return res;
}


// Builds a new chunk
static Header *build_chunk(void *head, size_t req) {
    Header *h = (Header *)head;
    size_t hdr = sizeof(Header);
    h->magic = HDR_MAGIC;
    h->next = NULL;
    h->size = req;
    h->free = 1;
    h->user_addr = (void *)((char *)h + hdr);
    printd("build_chunk: Built chunk %p with start address %p\n", (void *)h, h->user_addr);
    return h;
}


static inline Header *try_exact_header(void *ptr) {
    if (!ptr) return NULL;
    Header *h = (Header *)((char *)ptr - sizeof(Header));
    if (h->magic != HDR_MAGIC) return NULL;
    if (h->user_addr != ptr) return NULL;   // ensure exact-begin
    return h;
}


// Finds the Header pointer for which the real chunk region begins
static Header *begin_chunk_search(void *ptr) {
    if (!head_list) return NULL;

    Header *prev = head_list;
    Header *cur = head_list->next;
    uintptr_t comp_ptr = (uintptr_t)ptr;

    while (cur != NULL) {
        uintptr_t prev_start = (uintptr_t)prev->user_addr;
        uintptr_t cur_start  = (uintptr_t)cur->user_addr;
        if (comp_ptr >= prev_start && comp_ptr < cur_start) {
            printd("find_begin_chunk: Found starting header %p for given ptr %p\n", (void *)prev, ptr);
            return prev;
        }
        prev = cur;
        cur = cur->next;
    }

    // last block
    uintptr_t prev_start = (uintptr_t)prev->user_addr;
    uintptr_t prev_end = prev_start + prev->size;
    if (comp_ptr >= prev_start && comp_ptr < prev_end) {
        printd("find_begin_chunk: Found starting header %p for given ptr %p\n", (void *)prev, ptr);
        return prev;
    }

    printd("find_begin_chunk: Found starting header %p for given ptr %p\n", (void *)NULL, ptr);
    return NULL;
}


static Header *find_begin_chunk(void *ptr) {
    Header *h = try_exact_header(ptr);
    if (h) return h;
    return begin_chunk_search(ptr); // O(n) range scan fallback
}


// Finds the void pointer for which the next head should occupy 
static inline void *find_split_addr(Header *head, size_t req_size) {
    void *split_addr = (char*)head + sizeof(Header) + req_size;
    return split_addr;
}


// Splits a chunk into two, dividing the region to be used for other allocs
static Header *split(Header *head, size_t req_size) {
    if (!head) return NULL;

    size_t prev_payload = head->size;

    if (req_size >= prev_payload)
        return NULL;

    if (prev_payload < req_size + sizeof(Header) + 1)
        return NULL;

    size_t next_payload = align_down(prev_payload - req_size - sizeof(Header));
    if (next_payload == 0)
        return NULL;

    head->size = req_size;

    void *split_addr = find_split_addr(head, req_size);
    Header *next = build_chunk(split_addr, next_payload);
    
    // Boundary Guard
    size_t size_to_boundary = (size_t)((char *)sbrk(0) - ((char *)next + sizeof(Header)));
    if (next->size > size_to_boundary) return NULL;

    if (next == NULL) {
        printd("split: Failed to split chunk %p", head);
    }

    next->next = head->next;
    head->next = next;
    next->free = 1;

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
    Header *last  = lasts.last;

    if (!last) {
        printd("return_to_papa: Nothing to return...\n");
        return;
    }

    void *brk_now = sbrk(0);
    void *last_end = (void *)((char *)last + sizeof(Header) + last->size);

    if (!(last->free && last_end == brk_now && slast != NULL && last->size >= ALLOC_SIZE)) {
        printd("return_to_papa: Nothing to return...\n");
        return;
    }

    int res = brk((void *)last + sizeof(Header));
    if (res == 0) {
        slast->next = NULL;
        printd("return_to_papa: Set brk to %p, returned %zu bytes back to papa Operating System\n",
               (void *)last, last->size);
    } else {
        printd("return_to_papa: Attempted to set brk to %p, but failed to return %zu bytes back to papa Operating System\n",
               (void *)last, last->size);
    }
}


// Merges adjacent free chunks
// a: Chunk to be merged into
// b: Chunk to be merged
static Header *merge(Header *a, Header *b) {
    if (a == NULL || b == NULL) {
        return NULL;
    }

    // Calculate new chunk size
    size_t new_chunk_size = a->size + b->size + sizeof(Header);
    if (new_chunk_size >= SIZE_MAX) {
        return NULL;
    }

    if (new_chunk_size < a->size || new_chunk_size < b->size) {
        // Overflow detected!
        return NULL;
    }

    if (a->next == b) {
        a->size = new_chunk_size; 
        a->next = b->next;
    } else {
        return NULL;
    }

    printd("merge: Merged chunks %p and %p for total size of %zu\n", (void *)a, (void *)b, new_chunk_size);

    return a;
}


static inline int are_adjacent(Header *a, Header *b) {
    if (!a || !b) return 0;
    char *end_a = (char *)a + sizeof(Header) + a->size;
    return end_a == (char *)b;
}


// Coalesce only around `h` (the block being freed).
// prints number of merges performed (0, 1, or 2).
static Header *coalesce(void *ptr) {
    Header *h = find_begin_chunk(ptr);

    if (!h) return NULL;

    int merges = 0;

    Header *merge_head = h;

    Header *next = h->next;
    if (next && h->free && next->free && are_adjacent(h, next)) {
        merge_head = merge(h, next);
        if (!merge_head) {
            return NULL;
        }
        merges++;
        // after merge, h->next changed; keep going
    }

    // Find previous (SLL) and merge prev + h if possible
    Header *cur;
    Header *prev = NULL;

    for (cur = head_list; cur && cur != h; cur = cur->next) {
        prev = cur;
    }

    if (prev && prev->free && h->free && are_adjacent(prev, h)) {
        merge_head = merge(prev, h);
        if (!merge_head) {
            return NULL;
        }
        merges++;
        // Optional: after merging into prev, attempt prev + prev->next
        // to catch a chain created by the merge:
        Header *n2 = prev->next;
        if (n2 && prev->free && n2->free && are_adjacent(prev, n2)) {
            merge_head = merge(prev, n2);
            if (!merge_head) {
                return NULL;
            }
            merges++;
        }
    }

    printd("coalesce: Coalesced %d chunks\n", merges);
    return merge_head;
}


// Copy mem from src to dest
static void *copy(Header *head, size_t size) {
    void *ptr = master_alloc(size);
    if (ptr == head->user_addr) return head->user_addr;
    void *dest = memcpy(ptr, head->user_addr, head->size);
    printd("copy: Copied src %p to dest %p with source size %zu and dest size %zu\n", head->user_addr, ptr, head->size, size);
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
static int printb(int caller, int *ptr, size_t size, size_t nmemb) {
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
static void *master_realloc(void *ptr, size_t size) {
    if (size == 0) {
        master_free(ptr);
        printd("master_realloc: Returned NULL for ptr %p and size %zu\n", ptr, size);
        return NULL;
    }

    // Operate under assumption that size is aligned
    size = align_up(size);

    if (ptr == NULL) {
        return master_alloc(size);
    }

    Header *found = find_begin_chunk(ptr);
    if (found == NULL) {
        printd("master_realloc: Returned NULL for ptr %p on find chunk operation\n", ptr);
        return NULL;
    }

    // Attempt in-place expansion first
    // No backward expansion because the complexity isn't worth the extra space acquisition
    // Backward expansion also requires copying so it isn't any more efficient
    if (size > found->size) {
        // Expand forward
        while (found->size < size) {
            Header *n = found->next;
            if (!n || !n->free) break;
            merge(found, n);
        }

    }

    // Do copy if expansion failed to acquire size
    if (size > found->size) {
        void *dest = copy(found, size);
        master_free(found->user_addr);
        return dest;
    }

    // Split if MIN_SPLIT condition met
    if (found->size - size >= MIN_SPLIT) split(found, size);
    return found->user_addr;
}


static inline int block_is_last(Header *head) {
    if (head->next == NULL) return 1;
    return 0;
}


// Marks a block as free use and coalesces nearby blocks
static void master_free(void *ptr) {
    Header *found = find_begin_chunk(ptr);

    // If the returned found header is NULL, just do nothing because free causes
    // undefined behavior when passed undefined parameters
    if (found == NULL) return;

    if (found->free) {
        printd("master_free: Panic!!!: Chunk %p is already free! Undefined behavior!\n", (void *)found);
    }

    found->free = 1;
    Header *merge_head = coalesce(ptr);
    if (!merge_head) return;
    if (block_is_last(merge_head) && found->free) return_to_papa(); 
}


// Master allocation function
static void *master_alloc(size_t size) {
    // Initialize environment and heap region
    if (!inited) {
        init_environ();

        // Start region
        void *begin = sbrk(0);
        void *res = alloc_new(ALLOC_SIZE);
        if (res == NULL) return NULL;

        // Init first chunk
        Header *head = build_chunk(begin, align_up(ALLOC_SIZE - sizeof(Header)));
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
    int split_fail = 0;

    // Iterate through the linked list to find a suitable sized chunk
    while (cur != NULL) {
        // Chunk found so alloc there
        if (cur->free && (size <= cur->size)) {
            cur->free = 0;
            // If the chunk is larger than the min split threshold, split the chunk into two
            if (cur->size - size >= MIN_SPLIT) {
                Header *split_res = split(cur, size);

                // Boundary guard or other condition triggered
                if (split_res == NULL) {
                    split_fail = 1;
                    cur->free = 1;
                    break;
                }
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
    if (cur == NULL || split_fail) {
        printd("master_alloc: No existing chunk found, trying new alloc\n");
        Header *head;
        
        // If the previous chunk is free, extend it
        // else, create a new chunk
        if (prev->free) {
            size_t chunk_delta = align_up(size - prev->size);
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
            size_t req_size = size + sizeof(Header);
            size_t alloc_size = ALLOC_SIZE;

            while (req_size > alloc_size) {
                alloc_size = alloc_size + ALLOC_SIZE;
            }
            
            void *res = alloc_new(alloc_size);
            if (res == NULL) return NULL;

            // Create the required chunk
            head = build_chunk(res, size);
            head->free = 0;

            // Update head_list
            prev->next = head;
            printd("master_alloc: Created large chunk %p with size %zu...", (void *)head, head->size);
        } else {
            void *res = alloc_new(ALLOC_SIZE);
            if (res == NULL) return NULL;

            // Create the required chunk
            head = build_chunk(res, align_up(ALLOC_SIZE - sizeof(Header)));
            head->free = 1;
            prev->next = head;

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

// Malloc you know and love
void *malloc(size_t size) {
    void *user_address = master_alloc(size);

    printb(1, user_address, size, 0);
    return user_address;
}


// Calloc you know and love
void *calloc(size_t nmemb, size_t size) {
    if (nmemb >= SIZE_MAX || size >= SIZE_MAX) {
        return NULL;
    }

    void *user_address = master_alloc(nmemb * size);

    if (user_address) {
        memset(user_address, 0, nmemb * size);
    }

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
