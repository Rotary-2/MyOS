# 宿主侧 stdio 测试, 在 WSL/Ubuntu 下直接:
#   make -C tests/stdio run
CC = gcc
CFLAGS = -std=gnu11 -O2 -Wall -Wextra -fno-builtin
KERNEL_LIB = ../../12/2/lib

all: test_stdio

stdio_host.o: $(KERNEL_LIB)/stdio.c $(KERNEL_LIB)/stdio.h $(KERNEL_LIB)/stdint.h
	$(CC) $(CFLAGS) -DSTDIO_HOST_TEST -c $(KERNEL_LIB)/stdio.c -o $@

test_stdio: test_stdio.c stdio_host.o $(KERNEL_LIB)/stdio.h
	$(CC) $(CFLAGS) test_stdio.c stdio_host.o -o $@

run: test_stdio
	./test_stdio

test: run

clean:
	rm -f test_stdio stdio_host.o

.PHONY: all run test clean
