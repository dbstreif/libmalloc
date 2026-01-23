#include "../malloc.h"
#include <assert.h>
#include <stdio.h>

/*
int test_printb1() {
    int p = 0x583734;
    int res = printb(1, &p, 100, 0);
    if (res < 0) {
        return res;
    }
    return 0;
}

int test_printb2() {
    int p = 0x583734;
    int res = printb(2, &p, 100, 3);
    if (res < 0) {
        return res;
    }
    return 0;
}

int test_printb3() {
    int p = 0x583734;
    int res = printb(3, &p, 0, 0);
    if (res < 0) {
        return res;
    }
    return 0;
}

int test_printb4() {
    int p = 0x583734;
    int res = printb(4, &p, 0, 0);
    if (res < 0) {
        return res;
    }
    return 0;
}

int test_printb5() {
    int p = 0x583734;
    int res = printb(5, &p, 0, 0);
    if (res < 0) {
        return res;
    }
    return 0;
}
*/

int main() {
    // init_environ();
    // printf("Printb1 returned with: %d\n", test_printb1());
    // printf("Printb2 returned with: %d\n", test_printb2());
    // printf("Printb3 returned with: %d\n", test_printb3());
    // printf("Printb4 returned with: %d\n", test_printb4());
    // printf("Printb5 returned with: %d\n", test_printb5());

    for (int i=0;i<200000;i++){
        char *p = malloc(60);
        if(!p){ puts("NULL"); return 1; }
        p[0]='x';
        free(p);
    }
    puts("ok");
    
    return 0;
}
