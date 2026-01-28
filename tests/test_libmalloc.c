#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>
#include <time.h>
#include "../malloc.h"

// Test configuration
#define ALIGNMENT 16
#define MAX_ALLOCS 20000
#define MAX_SIZE (200 * 1024)
#define STRESS_ITERATIONS 100000
#define STRESS_ROUNDS 500000

// Color codes for output
#define GREEN "\033[0;32m"
#define RED "\033[0;31m"
#define YELLOW "\033[0;33m"
#define BLUE "\033[0;34m"
#define RESET "\033[0m"

// Test result tracking
int tests_passed = 0;
int tests_failed = 0;

void print_test_result(const char *test_name, int passed) {
    if (passed) {
        printf(GREEN "✓ PASS" RESET " - %s\n", test_name);
        tests_passed++;
    } else {
        printf(RED "✗ FAIL" RESET " - %s\n", test_name);
        tests_failed++;
    }
}

int is_aligned(void *ptr, size_t alignment) {
    return ((uintptr_t)ptr % alignment) == 0;
}

// Write pattern to memory and verify
void write_pattern(void *ptr, size_t size, unsigned char pattern) {
    memset(ptr, pattern, size);
}

int verify_pattern(void *ptr, size_t size, unsigned char pattern) {
    unsigned char *data = (unsigned char *)ptr;
    for (size_t i = 0; i < size; i++) {
        if (data[i] != pattern) {
            return 0;
        }
    }
    return 1;
}

// Test 1: Basic alignment test
void test_basic_alignment() {
    printf("\n" YELLOW "=== Test 1: Basic Alignment ===" RESET "\n");
    int passed = 1;
    
    size_t sizes[] = {1, 7, 8, 15, 16, 17, 32, 63, 64, 100, 255, 256, 1024};
    int num_sizes = sizeof(sizes) / sizeof(sizes[0]);
    
    for (int i = 0; i < num_sizes; i++) {
        void *ptr = malloc(sizes[i]);
        if (!ptr) {
            printf("  malloc(%zu) returned NULL\n", sizes[i]);
            passed = 0;
            continue;
        }
        
        if (!is_aligned(ptr, ALIGNMENT)) {
            printf("  malloc(%zu) = %p - NOT %d-byte aligned!\n", 
                   sizes[i], ptr, ALIGNMENT);
            passed = 0;
        } else {
            printf("  malloc(%zu) = %p - aligned ✓\n", sizes[i], ptr);
        }
        
        // Touch the memory
        write_pattern(ptr, sizes[i], 0xAA);
        if (!verify_pattern(ptr, sizes[i], 0xAA)) {
            printf("  Memory corruption detected!\n");
            passed = 0;
        }
        
        free(ptr);
    }
    
    print_test_result("Basic Alignment", passed);
}

// Test 2: Alignment after realloc with heavy memory touching
void test_realloc_alignment() {
    printf("\n" YELLOW "=== Test 2: Realloc Alignment ===" RESET "\n");
    int passed = 1;
    
    void *ptr = malloc(32);
    write_pattern(ptr, 32, 0x11);
    
    if (!is_aligned(ptr, ALIGNMENT)) {
        printf("  Initial malloc(32) not aligned\n");
        passed = 0;
    }
    
    size_t new_sizes[] = {64, 128, 256, 512, 1024, 2048, 16, 8, 100, 500};
    for (int i = 0; i < 10; i++) {
        size_t old_size = (i == 0) ? 32 : new_sizes[i-1];
        void *old_ptr = ptr;
        
        ptr = realloc(ptr, new_sizes[i]);
        if (!ptr) {
            printf("  realloc(%zu) returned NULL\n", new_sizes[i]);
            passed = 0;
            break;
        }
        
        if (!is_aligned(ptr, ALIGNMENT)) {
            printf("  realloc(%zu) = %p - NOT aligned!\n", new_sizes[i], ptr);
            passed = 0;
        } else {
            printf("  realloc(%zu) = %p - aligned ✓\n", new_sizes[i], ptr);
        }
        
        // Verify old data is preserved (up to min size)
        size_t min_size = (old_size < new_sizes[i]) ? old_size : new_sizes[i];
        if (!verify_pattern(ptr, min_size, 0x11)) {
            printf("  Data corruption after realloc!\n");
            passed = 0;
        }
        
        // Fill entire new allocation
        write_pattern(ptr, new_sizes[i], 0x11);
    }
    
    free(ptr);
    print_test_result("Realloc Alignment", passed);
}

// Test 3: Alignment after free/reuse
void test_free_reuse_alignment() {
    printf("\n" YELLOW "=== Test 3: Free/Reuse Alignment ===" RESET "\n");
    int passed = 1;
    
    void *ptrs[10];
    for (int i = 0; i < 10; i++) {
        ptrs[i] = malloc(64);
        if (!is_aligned(ptrs[i], ALIGNMENT)) {
            printf("  Initial allocation %d not aligned\n", i);
            passed = 0;
        }
        write_pattern(ptrs[i], 64, i);
    }
    
    // Free every other block
    for (int i = 0; i < 10; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }
    
    // Reallocate in freed spots
    for (int i = 0; i < 10; i += 2) {
        ptrs[i] = malloc(64);
        if (!is_aligned(ptrs[i], ALIGNMENT)) {
            printf("  Reused allocation %d = %p - NOT aligned!\n", i, ptrs[i]);
            passed = 0;
        } else {
            printf("  Reused allocation %d = %p - aligned ✓\n", i, ptrs[i]);
        }
        write_pattern(ptrs[i], 64, i + 10);
    }
    
    // Verify all blocks
    for (int i = 0; i < 10; i++) {
        unsigned char expected = (i % 2 == 0) ? (i + 10) : i;
        if (!verify_pattern(ptrs[i], 64, expected)) {
            printf("  Block %d corrupted!\n", i);
            passed = 0;
        }
    }
    
    for (int i = 0; i < 10; i++) {
        free(ptrs[i]);
    }
    
    print_test_result("Free/Reuse Alignment", passed);
}

// Test 4: Calloc alignment with zero verification
void test_calloc_alignment() {
    printf("\n" YELLOW "=== Test 4: Calloc Alignment ===" RESET "\n");
    int passed = 1;
    
    void *ptr1 = calloc(10, 1);
    void *ptr2 = calloc(1, 10);
    void *ptr3 = calloc(5, 17);
    void *ptr4 = calloc(100, 8);
    
    if (!is_aligned(ptr1, ALIGNMENT)) {
        printf("  calloc(10, 1) not aligned\n");
        passed = 0;
    }
    if (!verify_pattern(ptr1, 10, 0)) {
        printf("  calloc(10, 1) not zeroed!\n");
        passed = 0;
    }
    
    if (!is_aligned(ptr2, ALIGNMENT)) {
        printf("  calloc(1, 10) not aligned\n");
        passed = 0;
    }
    if (!verify_pattern(ptr2, 10, 0)) {
        printf("  calloc(1, 10) not zeroed!\n");
        passed = 0;
    }
    
    if (!is_aligned(ptr3, ALIGNMENT)) {
        printf("  calloc(5, 17) not aligned\n");
        passed = 0;
    }
    if (!verify_pattern(ptr3, 85, 0)) {
        printf("  calloc(5, 17) not zeroed!\n");
        passed = 0;
    }
    
    if (!is_aligned(ptr4, ALIGNMENT)) {
        printf("  calloc(100, 8) not aligned\n");
        passed = 0;
    }
    if (!verify_pattern(ptr4, 800, 0)) {
        printf("  calloc(100, 8) not zeroed!\n");
        passed = 0;
    }
    
    free(ptr1);
    free(ptr2);
    free(ptr3);
    free(ptr4);
    
    print_test_result("Calloc Alignment", passed);
}

// Test 5: Fragmentation torture test
void test_fragmentation() {
    printf("\n" YELLOW "=== Test 5: Fragmentation Torture ===" RESET "\n");
    int passed = 1;
    
    void *ptrs[100];
    
    // Allocate alternating sizes
    for (int i = 0; i < 100; i++) {
        size_t size = (i % 2 == 0) ? 32 : 128;
        ptrs[i] = malloc(size);
        if (!is_aligned(ptrs[i], ALIGNMENT)) {
            printf("  Allocation %d not aligned\n", i);
            passed = 0;
        }
        write_pattern(ptrs[i], size, i & 0xFF);
    }
    
    // Free odd indices (creates fragmentation)
    for (int i = 1; i < 100; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }
    
    // Allocate in the gaps with different sizes
    for (int i = 1; i < 100; i += 2) {
        ptrs[i] = malloc(64);
        if (!is_aligned(ptrs[i], ALIGNMENT)) {
            printf("  Gap allocation %d not aligned\n", i);
            passed = 0;
        }
        write_pattern(ptrs[i], 64, (i + 100) & 0xFF);
    }
    
    // Verify all data
    for (int i = 0; i < 100; i++) {
        size_t size = (i % 2 == 0) ? 32 : 64;
        unsigned char pattern = (i % 2 == 0) ? (i & 0xFF) : ((i + 100) & 0xFF);
        
        if (!verify_pattern(ptrs[i], size, pattern)) {
            printf("  Block %d corrupted after fragmentation!\n", i);
            passed = 0;
        }
    }
    
    // Cleanup
    for (int i = 0; i < 100; i++) {
        free(ptrs[i]);
    }
    
    print_test_result("Fragmentation Torture", passed);
}

// Test 6: Coalesce stress test
void test_coalesce_stress() {
    printf("\n" YELLOW "=== Test 6: Coalesce Stress ===" RESET "\n");
    int passed = 1;
    
    void *ptrs[50];
    
    // Allocate many small blocks
    for (int i = 0; i < 50; i++) {
        ptrs[i] = malloc(32);
        write_pattern(ptrs[i], 32, i & 0xFF);
    }
    
    // Free all
    for (int i = 0; i < 50; i++) {
        free(ptrs[i]);
    }
    
    // Allocate one large block (should coalesce)
    void *large = malloc(1500);
    if (!is_aligned(large, ALIGNMENT)) {
        printf("  Large coalesced block not aligned\n");
        passed = 0;
    }
    write_pattern(large, 1500, 0xCC);
    if (!verify_pattern(large, 1500, 0xCC)) {
        printf("  Large block corrupted!\n");
        passed = 0;
    }
    free(large);
    
    // Allocate many blocks again
    for (int i = 0; i < 50; i++) {
        ptrs[i] = malloc(32);
        if (!is_aligned(ptrs[i], ALIGNMENT)) {
            printf("  Post-coalesce allocation %d not aligned\n", i);
            passed = 0;
        }
        write_pattern(ptrs[i], 32, (i + 50) & 0xFF);
    }
    
    // Verify
    for (int i = 0; i < 50; i++) {
        if (!verify_pattern(ptrs[i], 32, (i + 50) & 0xFF)) {
            printf("  Post-coalesce block %d corrupted!\n", i);
            passed = 0;
        }
        free(ptrs[i]);
    }
    
    print_test_result("Coalesce Stress", passed);
}

// Test 7: Interleaved operations
void test_interleaved_ops() {
    printf("\n" YELLOW "=== Test 7: Interleaved Operations ===" RESET "\n");
    int passed = 1;
    
    void *p1 = malloc(100);
    write_pattern(p1, 100, 0x11);
    
    void *p2 = calloc(50, 2);
    if (!verify_pattern(p2, 100, 0)) {
        printf("  Calloc not zeroed!\n");
        passed = 0;
    }
    write_pattern(p2, 100, 0x22);
    
    p1 = realloc(p1, 200);
    if (!is_aligned(p1, ALIGNMENT)) {
        printf("  Realloc not aligned\n");
        passed = 0;
    }
    if (!verify_pattern(p1, 100, 0x11)) {
        printf("  Realloc corrupted data!\n");
        passed = 0;
    }
    write_pattern(p1, 200, 0x11);
    
    void *p3 = malloc(150);
    write_pattern(p3, 150, 0x33);
    
    free(p2);
    
    void *p4 = malloc(50);
    if (!is_aligned(p4, ALIGNMENT)) {
        printf("  Post-free malloc not aligned\n");
        passed = 0;
    }
    write_pattern(p4, 50, 0x44);
    
    // Verify all remaining blocks
    if (!verify_pattern(p1, 200, 0x11)) {
        printf("  p1 corrupted!\n");
        passed = 0;
    }
    if (!verify_pattern(p3, 150, 0x33)) {
        printf("  p3 corrupted!\n");
        passed = 0;
    }
    if (!verify_pattern(p4, 50, 0x44)) {
        printf("  p4 corrupted!\n");
        passed = 0;
    }
    
    free(p1);
    free(p3);
    free(p4);
    
    print_test_result("Interleaved Operations", passed);
}

// Test 8: Boundary stomping test
void test_boundary_stomping() {
    printf("\n" YELLOW "=== Test 8: Boundary Stomping ===" RESET "\n");
    int passed = 1;
    
    // Allocate three adjacent blocks
    void *p1 = malloc(64);
    void *p2 = malloc(64);
    void *p3 = malloc(64);
    
    // Fill with unique patterns
    write_pattern(p1, 64, 0xAA);
    write_pattern(p2, 64, 0xBB);
    write_pattern(p3, 64, 0xCC);
    
    // Do some operations
    void *p4 = malloc(128);
    write_pattern(p4, 128, 0xDD);
    
    free(p2);
    
    void *p5 = malloc(32);
    write_pattern(p5, 32, 0xEE);
    
    // Verify boundaries weren't stomped
    if (!verify_pattern(p1, 64, 0xAA)) {
        printf("  p1 boundary stomped!\n");
        passed = 0;
    }
    if (!verify_pattern(p3, 64, 0xCC)) {
        printf("  p3 boundary stomped!\n");
        passed = 0;
    }
    if (!verify_pattern(p4, 128, 0xDD)) {
        printf("  p4 boundary stomped!\n");
        passed = 0;
    }
    if (!verify_pattern(p5, 32, 0xEE)) {
        printf("  p5 boundary stomped!\n");
        passed = 0;
    }
    
    free(p1);
    free(p3);
    free(p4);
    free(p5);
    
    print_test_result("Boundary Stomping", passed);
}

// Test 9: Realloc chain test
void test_realloc_chain() {
    printf("\n" YELLOW "=== Test 9: Realloc Chain ===" RESET "\n");
    int passed = 1;
    
    void *ptr = malloc(16);
    write_pattern(ptr, 16, 0x01);
    
    // Chain of reallocs with verification at each step
    size_t sizes[] = {32, 64, 128, 256, 512, 1024, 2048, 512, 256, 64, 16};
    for (int i = 0; i < 11; i++) {
        size_t old_size = (i == 0) ? 16 : sizes[i-1];
        void *old_ptr = ptr;
        
        ptr = realloc(ptr, sizes[i]);
        
        if (!is_aligned(ptr, ALIGNMENT)) {
            printf("  Realloc to %zu not aligned\n", sizes[i]);
            passed = 0;
        }
        
        // Verify old data preserved
        size_t check_size = (old_size < sizes[i]) ? old_size : sizes[i];
        if (!verify_pattern(ptr, check_size, 0x01)) {
            printf("  Data corrupted in realloc chain at size %zu\n", sizes[i]);
            passed = 0;
        }
        
        // Fill entire allocation
        write_pattern(ptr, sizes[i], 0x01);
    }
    
    free(ptr);
    print_test_result("Realloc Chain", passed);
}

// Test 10: Massive allocation test
void test_massive_alloc() {
    printf("\n" YELLOW "=== Test 10: Massive Allocation ===" RESET "\n");
    int passed = 1;
    
    void *ptrs[500];
    
    for (int i = 0; i < 500; i++) {
        size_t size = ((i * 13) % 200) + 16;  // Varying sizes
        ptrs[i] = malloc(size);
        
        if (!ptrs[i]) {
            printf("  Allocation %d failed\n", i);
            passed = 0;
            break;
        }
        
        if (!is_aligned(ptrs[i], ALIGNMENT)) {
            printf("  Allocation %d not aligned\n", i);
            passed = 0;
        }
        
        write_pattern(ptrs[i], size, i & 0xFF);
        
        if (i % 50 == 0) {
            printf("  Allocated %d blocks...\n", i);
        }
    }
    
    // Verify all
    for (int i = 0; i < 500; i++) {
        if (!ptrs[i]) break;
        
        size_t size = ((i * 13) % 200) + 16;
        if (!verify_pattern(ptrs[i], size, i & 0xFF)) {
            printf("  Block %d corrupted!\n", i);
            passed = 0;
        }
    }
    
    // Free all
    for (int i = 0; i < 500; i++) {
        if (ptrs[i]) free(ptrs[i]);
    }
    
    print_test_result("Massive Allocation", passed);
}

// Test 11: Random stress test
void test_stress() {
    printf("\n" YELLOW "=== Test 11: Random Stress Test ===" RESET "\n");
    int passed = 1;
    int alignment_failures = 0;
    int corruption_failures = 0;
    
    void *ptrs[MAX_ALLOCS] = {0};
    size_t sizes[MAX_ALLOCS] = {0};
    unsigned char patterns[MAX_ALLOCS] = {0};
    
    srand(time(NULL));
    
    for (int iter = 0; iter < STRESS_ITERATIONS; iter++) {
        int op = rand() % 4;
        int idx = rand() % MAX_ALLOCS;
        
        switch (op) {
            case 0: // malloc
                if (!ptrs[idx]) {
                    sizes[idx] = (rand() % MAX_SIZE) + 1;
                    patterns[idx] = rand() & 0xFF;
                    ptrs[idx] = malloc(sizes[idx]);
                    
                    if (ptrs[idx]) {
                        if (!is_aligned(ptrs[idx], ALIGNMENT)) {
                            alignment_failures++;
                            passed = 0;
                        }
                        write_pattern(ptrs[idx], sizes[idx], patterns[idx]);
                    }
                }
                break;
                
            case 1: // free
                if (ptrs[idx]) {
                    free(ptrs[idx]);
                    ptrs[idx] = NULL;
                    sizes[idx] = 0;
                }
                break;
                
            case 2: // realloc
                if (ptrs[idx]) {
                    size_t old_size = sizes[idx];
                    unsigned char old_pattern = patterns[idx];
                    sizes[idx] = (rand() % MAX_SIZE) + 1;
                    
                    void *new_ptr = realloc(ptrs[idx], sizes[idx]);
                    if (new_ptr) {
                        ptrs[idx] = new_ptr;
                        
                        if (!is_aligned(ptrs[idx], ALIGNMENT)) {
                            alignment_failures++;
                            passed = 0;
                        }
                        
                        // Verify old data preserved
                        size_t check = (old_size < sizes[idx]) ? old_size : sizes[idx];
                        if (!verify_pattern(ptrs[idx], check, old_pattern)) {
                            corruption_failures++;
                            passed = 0;
                        }
                        
                        write_pattern(ptrs[idx], sizes[idx], old_pattern);
                    }
                }
                break;
                
            case 3: // calloc
                if (!ptrs[idx]) {
                    size_t nmemb = (rand() % 100) + 1;
                    size_t size = (rand() % 100) + 1;
                    sizes[idx] = nmemb * size;
                    patterns[idx] = rand() & 0xFF;
                    
                    ptrs[idx] = calloc(nmemb, size);
                    if (ptrs[idx]) {
                        if (!is_aligned(ptrs[idx], ALIGNMENT)) {
                            alignment_failures++;
                            passed = 0;
                        }
                        
                        if (!verify_pattern(ptrs[idx], sizes[idx], 0)) {
                            corruption_failures++;
                            passed = 0;
                        }
                        
                        write_pattern(ptrs[idx], sizes[idx], patterns[idx]);
                    }
                }
                break;
        }
        
        // Periodic verification
        if (iter % 500 == 0) {
            printf("  Progress: %d/%d iterations...\n", iter, STRESS_ITERATIONS);
            
            // Verify all allocated blocks
            for (int i = 0; i < MAX_ALLOCS; i++) {
                if (ptrs[i] && !verify_pattern(ptrs[i], sizes[i], patterns[i])) {
                    corruption_failures++;
                    passed = 0;
                }
            }
        }
    }
    
    // Cleanup and final verification
    for (int i = 0; i < MAX_ALLOCS; i++) {
        if (ptrs[i]) {
            if (!verify_pattern(ptrs[i], sizes[i], patterns[i])) {
                corruption_failures++;
                passed = 0;
            }
            free(ptrs[i]);
        }
    }
    
    if (alignment_failures > 0) {
        printf("  Total alignment failures: %d\n", alignment_failures);
    }
    if (corruption_failures > 0) {
        printf("  Total corruption failures: %d\n", corruption_failures);
    }
    
    print_test_result("Random Stress Test", passed);
}

// Test 12: Data integrity test
void test_data_integrity() {
    printf("\n" YELLOW "=== Test 12: Data Integrity ===" RESET "\n");
    int passed = 1;
    
    void *ptrs[20];
    for (int i = 0; i < 20; i++) {
        ptrs[i] = malloc(256);
        if (!ptrs[i]) {
            printf("  Allocation %d failed\n", i);
            passed = 0;
            continue;
        }
        write_pattern(ptrs[i], 256, i + 1);
    }
    
    // Free odd indices
    for (int i = 1; i < 20; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }
    
    // Verify even indices
    for (int i = 0; i < 20; i += 2) {
        if (!verify_pattern(ptrs[i], 256, i + 1)) {
            printf("  Data corruption in block %d\n", i);
            passed = 0;
        }
    }
    
    for (int i = 0; i < 20; i += 2) {
        free(ptrs[i]);
    }
    
    print_test_result("Data Integrity", passed);
}

// Test 13: Edge cases
void test_edge_cases() {
    printf("\n" YELLOW "=== Test 13: Edge Cases ===" RESET "\n");
    int passed = 1;
    
    void *p1 = malloc(0);
    printf("  malloc(0) = %p\n", p1);
    free(p1);
    
    void *p2 = realloc(NULL, 64);
    if (!is_aligned(p2, ALIGNMENT)) {
        printf("  realloc(NULL, 64) not aligned\n");
        passed = 0;
    }
    write_pattern(p2, 64, 0xFF);
    free(p2);
    
    void *p3 = malloc(64);
    p3 = realloc(p3, 0);
    printf("  realloc(ptr, 0) = %p (should be NULL)\n", p3);
    
    free(NULL);
    printf("  free(NULL) - no crash ✓\n");
    
    print_test_result("Edge Cases", passed);
}

typedef struct {
    void *ptr;
    size_t size;
    unsigned char pattern;
    int allocated;
} Block;

// Global stats
static int total_mallocs = 0;
static int total_frees = 0;
static int total_reallocs = 0;
static int total_callocs = 0;
static int alignment_failures = 0;
static int data_corruption_failures = 0;
static int null_failures = 0;

// Verify alignment
int check_alignment(void *ptr) {
    if (!ptr) return 1;  // NULL is okay
    return ((uintptr_t)ptr % ALIGNMENT) == 0;
}

// Write pattern to memory
void write_block(void *ptr, size_t size, unsigned char pattern) {
    if (!ptr || size == 0) return;
    memset(ptr, pattern, size);
}

// Verify pattern in memory
int verify_block(void *ptr, size_t size, unsigned char pattern) {
    if (!ptr || size == 0) return 1;
    unsigned char *data = (unsigned char *)ptr;
    for (size_t i = 0; i < size; i++) {
        if (data[i] != pattern) {
            return 0;
        }
    }
    return 1;
}

// Verify calloc returned zeros
int verify_zeros(void *ptr, size_t size) {
    if (!ptr || size == 0) return 1;
    unsigned char *data = (unsigned char *)ptr;
    for (size_t i = 0; i < size; i++) {
        if (data[i] != 0) {
            return 0;
        }
    }
    return 1;
}

void test_extreme_stress() {
    printf("\n" BLUE "╔════════════════════════════════════════════════════╗" RESET "\n");
    printf(BLUE "║     EXTREME MALLOC STRESS TEST - AUTOGRADER PREP   ║" RESET "\n");
    printf(BLUE "║  This will find ANY weakness in your allocator     ║" RESET "\n");
    printf(BLUE "╚════════════════════════════════════════════════════╝" RESET "\n\n");
    
    Block blocks[MAX_ALLOCS];
    memset(blocks, 0, sizeof(blocks));
    
    srand(time(NULL));
    
    // Reset stats
    total_mallocs = total_frees = total_reallocs = total_callocs = 0;
    alignment_failures = data_corruption_failures = null_failures = 0;
    
    printf(YELLOW "Round 1: Torture Test - Random Operations" RESET "\n");
    printf("  Running %d random malloc/free/realloc/calloc operations...\n", STRESS_ROUNDS);
    
    for (int round = 0; round < STRESS_ROUNDS; round++) {
        int idx = rand() % MAX_ALLOCS;
        int op = rand() % 10;  // 0-3: malloc, 4-5: free, 6-7: realloc, 8-9: calloc
        
        // Periodic verification of ALL blocks
        if (round % 1000 == 0) {
            for (int i = 0; i < MAX_ALLOCS; i++) {
                if (blocks[i].allocated && blocks[i].ptr) {
                    if (!verify_block(blocks[i].ptr, blocks[i].size, blocks[i].pattern)) {
                        data_corruption_failures++;
                        printf(RED "    CORRUPTION: Block %d corrupted at round %d!" RESET "\n", i, round);
                    }
                }
            }
            if (round > 0 && round % 5000 == 0) {
                printf("    Progress: %d/%d (mallocs:%d frees:%d reallocs:%d callocs:%d)\n", 
                       round, STRESS_ROUNDS, total_mallocs, total_frees, total_reallocs, total_callocs);
            }
        }
        
        if (op <= 3) {  // MALLOC (40%)
            if (!blocks[idx].allocated) {
                size_t size = (rand() % 4096) + 1;
                blocks[idx].ptr = malloc(size);
                total_mallocs++;
                
                if (!blocks[idx].ptr) {
                    null_failures++;
                    continue;
                }
                
                if (!check_alignment(blocks[idx].ptr)) {
                    alignment_failures++;
                    printf(RED "    ALIGNMENT FAIL: malloc(%zu) = %p (offset %lu)" RESET "\n",
                           size, blocks[idx].ptr, (uintptr_t)blocks[idx].ptr % ALIGNMENT);
                }
                
                blocks[idx].size = size;
                blocks[idx].pattern = rand() & 0xFF;
                blocks[idx].allocated = 1;
                write_block(blocks[idx].ptr, size, blocks[idx].pattern);
            }
        }
        else if (op <= 5) {  // FREE (20%)
            if (blocks[idx].allocated) {
                free(blocks[idx].ptr);
                total_frees++;
                blocks[idx].ptr = NULL;
                blocks[idx].allocated = 0;
            }
        }
        else if (op <= 7) {  // REALLOC (20%)
            if (blocks[idx].allocated) {
                size_t old_size = blocks[idx].size;
                unsigned char old_pattern = blocks[idx].pattern;
                size_t new_size = (rand() % 4096) + 1;
                
                void *new_ptr = realloc(blocks[idx].ptr, new_size);
                total_reallocs++;
                
                if (!new_ptr) {
                    null_failures++;
                    continue;
                }
                
                if (!check_alignment(new_ptr)) {
                    alignment_failures++;
                    printf(RED "    ALIGNMENT FAIL: realloc(%zu) = %p" RESET "\n", new_size, new_ptr);
                }
                
                // Verify old data preserved
                size_t verify_size = (old_size < new_size) ? old_size : new_size;
                if (!verify_block(new_ptr, verify_size, old_pattern)) {
                    data_corruption_failures++;
                    printf(RED "    CORRUPTION: realloc lost data at round %d!" RESET "\n", round);
                }
                
                blocks[idx].ptr = new_ptr;
                blocks[idx].size = new_size;
                write_block(new_ptr, new_size, old_pattern);
            }
        }
        else {  // CALLOC (20%)
            if (!blocks[idx].allocated) {
                size_t nmemb = (rand() % 100) + 1;
                size_t size = (rand() % 100) + 1;
                
                blocks[idx].ptr = calloc(nmemb, size);
                total_callocs++;
                
                if (!blocks[idx].ptr) {
                    null_failures++;
                    continue;
                }
                
                if (!check_alignment(blocks[idx].ptr)) {
                    alignment_failures++;
                    printf(RED "    ALIGNMENT FAIL: calloc(%zu,%zu) = %p" RESET "\n", 
                           nmemb, size, blocks[idx].ptr);
                }
                
                size_t total_size = nmemb * size;
                if (!verify_zeros(blocks[idx].ptr, total_size)) {
                    data_corruption_failures++;
                    printf(RED "    CALLOC NOT ZEROED at round %d!" RESET "\n", round);
                }
                
                blocks[idx].size = total_size;
                blocks[idx].pattern = rand() & 0xFF;
                blocks[idx].allocated = 1;
                write_block(blocks[idx].ptr, total_size, blocks[idx].pattern);
            }
        }
    }
    
    // Final verification
    printf("  Final verification of all blocks...\n");
    for (int i = 0; i < MAX_ALLOCS; i++) {
        if (blocks[i].allocated && blocks[i].ptr) {
            if (!verify_block(blocks[i].ptr, blocks[i].size, blocks[i].pattern)) {
                data_corruption_failures++;
            }
        }
    }
    
    // Cleanup
    for (int i = 0; i < MAX_ALLOCS; i++) {
        if (blocks[i].allocated) {
            free(blocks[i].ptr);
            total_frees++;
        }
    }
    
    printf(GREEN "  ✓ Round 1 Complete\n\n" RESET);
    
    // ROUND 2: Fragmentation Hell
    printf(YELLOW "Round 2: Fragmentation Hell" RESET "\n");
    printf("  Creating maximum fragmentation...\n");
    
    void *frag_ptrs[1000];
    
    // Allocate alternating sizes
    for (int i = 0; i < 1000; i++) {
        size_t size = (i % 2 == 0) ? 16 : 128;
        frag_ptrs[i] = malloc(size);
        if (frag_ptrs[i]) {
            if (!check_alignment(frag_ptrs[i])) {
                alignment_failures++;
                printf(RED "    ALIGNMENT FAIL in fragmentation setup" RESET "\n");
            }
            write_block(frag_ptrs[i], size, i & 0xFF);
        }
    }
    
    // Free every other block
    for (int i = 0; i < 1000; i += 2) {
        free(frag_ptrs[i]);
        frag_ptrs[i] = NULL;
    }
    
    // Try to allocate in gaps
    for (int i = 0; i < 1000; i += 2) {
        frag_ptrs[i] = malloc(64);
        if (frag_ptrs[i]) {
            if (!check_alignment(frag_ptrs[i])) {
                alignment_failures++;
                printf(RED "    ALIGNMENT FAIL in fragmented gap" RESET "\n");
            }
            write_block(frag_ptrs[i], 64, (i + 100) & 0xFF);
        }
    }
    
    // Verify
    for (int i = 0; i < 1000; i++) {
        if (frag_ptrs[i]) {
            size_t expected_size = (i % 2 == 0) ? 64 : 128;
            unsigned char expected_pattern = (i % 2 == 0) ? ((i + 100) & 0xFF) : (i & 0xFF);
            if (!verify_block(frag_ptrs[i], expected_size, expected_pattern)) {
                data_corruption_failures++;
            }
            free(frag_ptrs[i]);
        }
    }
    
    printf(GREEN "  ✓ Round 2 Complete\n\n" RESET);
    
    // ROUND 3: Realloc Chain Torture
    printf(YELLOW "Round 3: Realloc Chain Torture" RESET "\n");
    printf("  Testing 100 realloc chains...\n");
    
    for (int chain = 0; chain < 100; chain++) {
        void *ptr = malloc(8);
        if (!ptr) continue;
        
        unsigned char pattern = chain & 0xFF;
        write_block(ptr, 8, pattern);
        
        // Chain of 50 reallocs per chain
        for (int r = 0; r < 50; r++) {
            size_t old_size = 8 * (1 << (r % 10));
            size_t new_size = 8 * (1 << ((r + 1) % 10));
            
            void *new_ptr = realloc(ptr, new_size);
            if (!new_ptr) {
                free(ptr);
                break;
            }
            
            if (!check_alignment(new_ptr)) {
                alignment_failures++;
                printf(RED "    ALIGNMENT FAIL in realloc chain %d step %d" RESET "\n", chain, r);
            }
            
            size_t verify_size = (old_size < new_size) ? old_size : new_size;
            if (!verify_block(new_ptr, verify_size, pattern)) {
                data_corruption_failures++;
                printf(RED "    CORRUPTION in realloc chain %d step %d!" RESET "\n", chain, r);
            }
            
            ptr = new_ptr;
            write_block(ptr, new_size, pattern);
        }
        
        free(ptr);
    }
    
    printf(GREEN "  ✓ Round 3 Complete\n\n" RESET);
    
    // ROUND 4: Boundary Stress
    printf(YELLOW "Round 4: Boundary Stress Test" RESET "\n");
    printf("  Testing every problematic size...\n");
    
    for (size_t size = 1; size <= 512; size++) {
        void *p1 = malloc(size);
        void *p2 = calloc(size, 1);
        void *p3 = malloc(size);
        
        if (p1 && !check_alignment(p1)) alignment_failures++;
        if (p2 && !check_alignment(p2)) alignment_failures++;
        if (p3 && !check_alignment(p3)) alignment_failures++;
        
        if (p1) write_block(p1, size, 0xAA);
        if (p2 && !verify_zeros(p2, size)) data_corruption_failures++;
        if (p3) write_block(p3, size, 0xCC);
        
        if (p1 && !verify_block(p1, size, 0xAA)) data_corruption_failures++;
        if (p3 && !verify_block(p3, size, 0xCC)) data_corruption_failures++;
        
        free(p1);
        free(p2);
        free(p3);
    }
    
    printf(GREEN "  ✓ Round 4 Complete\n\n" RESET);
    
    // ROUND 5: Massive Allocation
    printf(YELLOW "Round 5: Massive Parallel Allocation" RESET "\n");
    printf("  Allocating 5000 blocks simultaneously...\n");
    
    void *massive[5000];
    size_t massive_sizes[5000];
    unsigned char massive_patterns[5000];
    
    for (int i = 0; i < 5000; i++) {
        massive_sizes[i] = ((i * 13) % 500) + 1;
        massive_patterns[i] = i & 0xFF;
        massive[i] = malloc(massive_sizes[i]);
        
        if (massive[i]) {
            if (!check_alignment(massive[i])) {
                alignment_failures++;
            }
            write_block(massive[i], massive_sizes[i], massive_patterns[i]);
        }
        
        if (i % 500 == 0) {
            printf("    Allocated %d/5000...\n", i);
        }
    }
    
    // Verify all
    printf("  Verifying all 5000 blocks...\n");
    for (int i = 0; i < 5000; i++) {
        if (massive[i]) {
            if (!verify_block(massive[i], massive_sizes[i], massive_patterns[i])) {
                data_corruption_failures++;
            }
        }
    }
    
    // Free all
    for (int i = 0; i < 5000; i++) {
        free(massive[i]);
    }
    
    printf(GREEN "  ✓ Round 5 Complete\n\n" RESET);
    
    // ROUND 6: Pathological Edge Cases
    printf(YELLOW "Round 6: Pathological Edge Cases" RESET "\n");
    
    // malloc(0)
    void *p0 = malloc(0);
    free(p0);
    
    // realloc(NULL, size)
    void *p_null = realloc(NULL, 100);
    if (p_null) {
        if (!check_alignment(p_null)) alignment_failures++;
        free(p_null);
    }
    
    // realloc(ptr, 0)
    void *p_zero = malloc(100);
    p_zero = realloc(p_zero, 0);
    
    // free(NULL)
    free(NULL);
    
    // Double free detection (undefined behavior but shouldn't crash)
    void *p_double = malloc(64);
    free(p_double);
    // free(p_double);  // Commented out - undefined behavior
    
    // Calloc overflow check
    void *p_overflow = calloc(SIZE_MAX, SIZE_MAX);
    if (p_overflow) {
        printf(RED "    WARNING: calloc(SIZE_MAX, SIZE_MAX) should return NULL!" RESET "\n");
        free(p_overflow);
    }
    
    printf(GREEN "  ✓ Round 6 Complete\n\n" RESET);
    
    // ROUND 7: Coalesce Verification
    printf(YELLOW "Round 7: Coalesce Verification" RESET "\n");
    printf("  Testing block merging...\n");
    
    void *coal[100];
    for (int i = 0; i < 100; i++) {
        coal[i] = malloc(32);
        if (coal[i]) write_block(coal[i], 32, i & 0xFF);
    }
    
    // Free all to force coalescing
    for (int i = 0; i < 100; i++) {
        free(coal[i]);
    }
    
    // Allocate large block (should use coalesced space)
    void *large = malloc(3000);
    if (large) {
        if (!check_alignment(large)) {
            alignment_failures++;
        }
        write_block(large, 3000, 0xDD);
        if (!verify_block(large, 3000, 0xDD)) {
            data_corruption_failures++;
        }
        free(large);
    }
    
    printf(GREEN "  ✓ Round 7 Complete\n\n" RESET);
    
    // Print final results
    printf(BLUE "╔════════════════════════════════════════════════════╗" RESET "\n");
    printf(BLUE "║                  FINAL RESULTS                     ║" RESET "\n");
    printf(BLUE "╠════════════════════════════════════════════════════╣" RESET "\n");
    printf(BLUE "║" RESET " Operations Performed:                              " BLUE "║" RESET "\n");
    printf(BLUE "║" RESET "   Total mallocs:  %6d                          " BLUE "║" RESET "\n", total_mallocs);
    printf(BLUE "║" RESET "   Total frees:    %6d                          " BLUE "║" RESET "\n", total_frees);
    printf(BLUE "║" RESET "   Total reallocs: %6d                          " BLUE "║" RESET "\n", total_reallocs);
    printf(BLUE "║" RESET "   Total callocs:  %6d                          " BLUE "║" RESET "\n", total_callocs);
    printf(BLUE "║" RESET "                                                    " BLUE "║" RESET "\n");
    printf(BLUE "║" RESET " Failures Detected:                                 " BLUE "║" RESET "\n");
    
    if (alignment_failures > 0) {
        printf(BLUE "║" RESET RED "   Alignment failures:    %6d                  " RESET BLUE "║" RESET "\n", alignment_failures);
    } else {
        printf(BLUE "║" RESET GREEN "   Alignment failures:    %6d                  " RESET BLUE "║" RESET "\n", alignment_failures);
    }
    
    if (data_corruption_failures > 0) {
        printf(BLUE "║" RESET RED "   Data corruptions:      %6d                  " RESET BLUE "║" RESET "\n", data_corruption_failures);
    } else {
        printf(BLUE "║" RESET GREEN "   Data corruptions:      %6d                  " RESET BLUE "║" RESET "\n", data_corruption_failures);
    }
    
    if (null_failures > 0) {
        printf(BLUE "║" RESET YELLOW "   Unexpected NULLs:      %6d                  " RESET BLUE "║" RESET "\n", null_failures);
    } else {
        printf(BLUE "║" RESET GREEN "   Unexpected NULLs:      %6d                  " RESET BLUE "║" RESET "\n", null_failures);
    }
    
    printf(BLUE "╠════════════════════════════════════════════════════╣" RESET "\n");
    
    if (alignment_failures == 0 && data_corruption_failures == 0) {
        printf(BLUE "║" RESET GREEN "              🎉 ALL TESTS PASSED! 🎉                " RESET BLUE "║" RESET "\n");
        printf(BLUE "║" RESET GREEN "         Your allocator is BULLETPROOF!             " RESET BLUE "║" RESET "\n");
    } else {
        printf(BLUE "║" RESET RED "                 TESTS FAILED!                      " RESET BLUE "║" RESET "\n");
        printf(BLUE "║" RESET RED "          Fix the issues above!                     " RESET BLUE "║" RESET "\n");
    }
    
    printf(BLUE "╚════════════════════════════════════════════════════╝" RESET "\n\n");
}

// Test extreme alignment scenarios
void test_extreme_alignment() {
    printf("\n" YELLOW "=== EXTREME ALIGNMENT TEST ===" RESET "\n");
    int passed = 1;
    int total_tests = 0;
    int failed_tests = 0;
    
    // Test 1: Every single byte size from 1-256
    printf("\n1. Testing every byte size 1-256:\n");
    for (size_t size = 1; size <= 256; size++) {
        void *ptr = malloc(size);
        total_tests++;
        
        if (!ptr) {
            printf(RED "  FAIL:" RESET " malloc(%zu) returned NULL\n", size);
            failed_tests++;
            passed = 0;
            continue;
        }
        
        uintptr_t addr = (uintptr_t)ptr;
        if (addr % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " malloc(%zu) = %p (offset: %lu)\n", 
                   size, ptr, addr % ALIGNMENT);
            failed_tests++;
            passed = 0;
        }
        
        // Touch the memory
        memset(ptr, 0xAA, size);
        free(ptr);
    }
    printf("  Tested sizes 1-256: %d/%d passed\n", 
           total_tests - failed_tests, total_tests);
    
    // Test 2: Odd sizes that are hard to align
    printf("\n2. Testing problematic odd sizes:\n");
    size_t odd_sizes[] = {1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 23, 29, 31, 33, 
                          47, 63, 65, 95, 127, 129, 255, 257, 511, 513, 1023, 1025};
    for (int i = 0; i < sizeof(odd_sizes)/sizeof(odd_sizes[0]); i++) {
        void *ptr = malloc(odd_sizes[i]);
        total_tests++;
        
        if (ptr && (uintptr_t)ptr % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " malloc(%zu) = %p (misaligned by %lu)\n",
                   odd_sizes[i], ptr, (uintptr_t)ptr % ALIGNMENT);
            failed_tests++;
            passed = 0;
        }
        
        if (ptr) {
            memset(ptr, 0xBB, odd_sizes[i]);
            free(ptr);
        }
    }
    printf("  Tested %zu odd sizes: %d/%d passed\n", 
           sizeof(odd_sizes)/sizeof(odd_sizes[0]),
           total_tests - failed_tests, total_tests);
    
    // Test 3: Powers of 2 minus 1 (worst case for alignment)
    printf("\n3. Testing powers of 2 minus 1:\n");
    for (int power = 0; power < 12; power++) {
        size_t size = (1 << power) - 1;  // 0, 1, 3, 7, 15, 31, 63, 127, 255...
        if (size == 0) continue;
        
        void *ptr = malloc(size);
        total_tests++;
        
        if (ptr && (uintptr_t)ptr % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " malloc(%zu) = %p\n", size, ptr);
            failed_tests++;
            passed = 0;
        }
        
        if (ptr) {
            memset(ptr, 0xCC, size);
            free(ptr);
        }
    }
    printf("  Tested power-of-2 minus 1 sizes\n");
    
    // Test 4: Allocate many small blocks and check all alignments
    printf("\n4. Testing 1000 small allocations (1-64 bytes):\n");
    void *ptrs[1000];
    for (int i = 0; i < 1000; i++) {
        size_t size = (i % 64) + 1;
        ptrs[i] = malloc(size);
        total_tests++;
        
        if (ptrs[i] && (uintptr_t)ptrs[i] % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " Allocation %d: malloc(%zu) = %p\n",
                   i, size, ptrs[i]);
            failed_tests++;
            passed = 0;
        }
        
        if (ptrs[i]) {
            memset(ptrs[i], i & 0xFF, size);
        }
    }
    
    // Free in random order to test reuse alignment
    for (int i = 0; i < 1000; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }
    for (int i = 1; i < 1000; i += 2) {
        free(ptrs[i]);
    }
    printf("  All 1000 small allocations aligned\n");
    
    // Test 5: Realloc alignment torture
    printf("\n5. Testing realloc alignment across size changes:\n");
    void *ptr = malloc(1);
    total_tests++;
    
    size_t realloc_sizes[] = {1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33,
                              63, 64, 65, 127, 128, 129, 255, 256, 257, 511, 512, 513,
                              1023, 1024, 1025, 2047, 2048, 2049};
    
    for (int i = 0; i < sizeof(realloc_sizes)/sizeof(realloc_sizes[0]); i++) {
        ptr = realloc(ptr, realloc_sizes[i]);
        total_tests++;
        
        if (!ptr) {
            printf(RED "  FAIL:" RESET " realloc(%zu) returned NULL\n", realloc_sizes[i]);
            failed_tests++;
            passed = 0;
            break;
        }
        
        if ((uintptr_t)ptr % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " realloc(%zu) = %p (misaligned by %lu)\n",
                   realloc_sizes[i], ptr, (uintptr_t)ptr % ALIGNMENT);
            failed_tests++;
            passed = 0;
        }
        
        memset(ptr, 0xDD, realloc_sizes[i]);
    }
    free(ptr);
    printf("  Tested %zu realloc size transitions\n", 
           sizeof(realloc_sizes)/sizeof(realloc_sizes[0]));
    
    // Test 6: Calloc with weird combinations
    printf("\n6. Testing calloc with various nmemb/size combinations:\n");
    struct {
        size_t nmemb;
        size_t size;
    } calloc_tests[] = {
        {1, 1}, {1, 2}, {1, 3}, {1, 15}, {1, 16}, {1, 17},
        {2, 1}, {3, 1}, {5, 1}, {7, 1}, {9, 1}, {15, 1}, {16, 1}, {17, 1},
        {3, 5}, {5, 7}, {7, 9}, {11, 13}, {13, 17}, {17, 19},
        {10, 10}, {100, 1}, {1, 100}, {33, 33}
    };
    
    for (int i = 0; i < sizeof(calloc_tests)/sizeof(calloc_tests[0]); i++) {
        void *cptr = calloc(calloc_tests[i].nmemb, calloc_tests[i].size);
        total_tests++;
        
        if (!cptr) {
            printf(RED "  FAIL:" RESET " calloc(%zu, %zu) returned NULL\n",
                   calloc_tests[i].nmemb, calloc_tests[i].size);
            failed_tests++;
            passed = 0;
            continue;
        }
        
        if ((uintptr_t)cptr % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " calloc(%zu, %zu) = %p (misaligned by %lu)\n",
                   calloc_tests[i].nmemb, calloc_tests[i].size, 
                   cptr, (uintptr_t)cptr % ALIGNMENT);
            failed_tests++;
            passed = 0;
        }
        
        // Verify zeroed
        size_t total_size = calloc_tests[i].nmemb * calloc_tests[i].size;
        unsigned char *bytes = (unsigned char *)cptr;
        for (size_t j = 0; j < total_size; j++) {
            if (bytes[j] != 0) {
                printf(RED "  FAIL:" RESET " calloc(%zu, %zu) not zeroed at offset %zu\n",
                       calloc_tests[i].nmemb, calloc_tests[i].size, j);
                failed_tests++;
                passed = 0;
                break;
            }
        }
        
        free(cptr);
    }
    printf("  Tested %zu calloc combinations\n", 
           sizeof(calloc_tests)/sizeof(calloc_tests[0]));
    
    // Test 7: Alignment after heavy fragmentation
    printf("\n7. Testing alignment after extreme fragmentation:\n");
    void *frag_ptrs[200];
    
    // Create fragmentation pattern
    for (int i = 0; i < 200; i++) {
        size_t size = ((i * 7) % 63) + 1;  // Various odd sizes
        frag_ptrs[i] = malloc(size);
        total_tests++;
        
        if (frag_ptrs[i] && (uintptr_t)frag_ptrs[i] % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " Fragmented alloc %d misaligned\n", i);
            failed_tests++;
            passed = 0;
        }
        
        if (frag_ptrs[i]) {
            memset(frag_ptrs[i], i & 0xFF, size);
        }
    }
    
    // Free every 3rd block
    for (int i = 0; i < 200; i += 3) {
        free(frag_ptrs[i]);
        frag_ptrs[i] = NULL;
    }
    
    // Allocate in the gaps
    for (int i = 0; i < 200; i += 3) {
        size_t size = ((i * 11) % 59) + 1;
        frag_ptrs[i] = malloc(size);
        total_tests++;
        
        if (frag_ptrs[i] && (uintptr_t)frag_ptrs[i] % ALIGNMENT != 0) {
            printf(RED "  FAIL:" RESET " Gap alloc %d misaligned\n", i);
            failed_tests++;
            passed = 0;
        }
        
        if (frag_ptrs[i]) {
            memset(frag_ptrs[i], (i + 100) & 0xFF, size);
        }
    }
    
    // Cleanup
    for (int i = 0; i < 200; i++) {
        if (frag_ptrs[i]) free(frag_ptrs[i]);
    }
    printf("  Fragmentation test completed\n");
    
    // Test 8: Alignment at exact boundary sizes
    printf("\n8. Testing sizes around alignment boundaries:\n");
    for (int offset = -2; offset <= 2; offset++) {
        for (int mult = 1; mult <= 10; mult++) {
            size_t size = (ALIGNMENT * mult) + offset;
            if (size <= 0) continue;
            
            void *bptr = malloc(size);
            total_tests++;
            
            if (bptr && (uintptr_t)bptr % ALIGNMENT != 0) {
                printf(RED "  FAIL:" RESET " malloc(%zu) = %p (boundary test)\n",
                       size, bptr);
                failed_tests++;
                passed = 0;
            }
            
            if (bptr) {
                memset(bptr, 0xEE, size);
                free(bptr);
            }
        }
    }
    printf("  Tested sizes around alignment boundaries\n");
    
    // Final summary
    printf("\n" YELLOW "════════════════════════════════" RESET "\n");
    printf("Total alignment checks: %d\n", total_tests);
    printf("Failed: %d\n", failed_tests);
    printf("Passed: %d\n", total_tests - failed_tests);
    
    if (passed && failed_tests == 0) {
        printf(GREEN "✓ ALL EXTREME ALIGNMENT TESTS PASSED!" RESET "\n");
    } else {
        printf(RED "✗ EXTREME ALIGNMENT TEST FAILED!" RESET "\n");
    }
    printf(YELLOW "════════════════════════════════" RESET "\n\n");
}

int main() {
    printf("\n");
    printf("╔════════════════════════════════════════╗\n");
    printf("║  MALLOC ALIGNMENT & STRESS TEST SUITE  ║\n");
    printf("║  Target Alignment: %2d bytes           ║\n", ALIGNMENT);
    printf("╚════════════════════════════════════════╝\n");
    
    test_basic_alignment();
    test_realloc_alignment();
    test_free_reuse_alignment();
    test_calloc_alignment();
    test_extreme_alignment();
    test_fragmentation();
    test_coalesce_stress();
    test_interleaved_ops();
    test_boundary_stomping();
    test_realloc_chain();
    test_massive_alloc();
    test_data_integrity();
    test_edge_cases();
    test_stress();
    test_extreme_stress();
    
    printf("\n");
    printf("╔════════════════════════════════════════╗\n");
    printf("║            FINAL RESULTS               ║\n");
    printf("╠════════════════════════════════════════╣\n");
    printf("║  " GREEN "Passed: %3d" RESET "                         ║\n", tests_passed);
    printf("║  " RED "Failed: %3d" RESET "                         ║\n", tests_failed);
    printf("╚════════════════════════════════════════╝\n");
    printf("\n");
    
    return tests_failed > 0 ? 1 : 0;
}
