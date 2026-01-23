CC=gcc
AR = ar
CFLAGS += -Wall -g -O0 -fno-omit-frame-pointer -fpic -fno-builtin-malloc -fno-builtin-realloc -fno-builtin-free -fno-builtin-calloc
LDFLAGS = -L.
LDLIBS = -Wl,-Bstatic -lmalloc -Wl,-Bdynamic

LIB_OBJS = malloc.o alloc_helpers.o

LIB = libmalloc.a
SHARED = libmalloc.so

TEST = tests/test_libmalloc
TEST_OBJS = tests/test_libmalloc.o

all: $(LIB) $(SHARED)

$(LIB): $(LIB_OBJS)
	$(AR) rcs $@ $^

$(SHARED): $(LIB_OBJS)
	$(CC) $(CFLAGS) -shared -o $@ $^ 

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

tests/%.o: tests/%.c
	$(CC) $(CFLAGS) -c $< -o $@

$(TEST): $(TEST_OBJS) $(LIB_OBJS) $(LIB)
	$(CC) $(TEST_OBJS) $(LDFLAGS) $(LDLIBS) -o $@

test: $(TEST)
	DEBUG_MALLOC=2 ./$(TEST)

clean:
	rm -rf $(LIB_OBJS) $(TEST_OBJS) *~ TAGS core $(LIB) $(SHARED) $(TEST)

.PHONY: all clean test
