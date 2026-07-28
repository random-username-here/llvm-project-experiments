#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static uint64_t fact(uint64_t N) {
    uint64_t Res = 0;
    if (N < 2) {
        Res = 1;
    } else {
        uint64_t Next = fact(N - 1);
        Res = N * Next;
    }
    return Res;
}

int main(int argc, char **argv) {
    uint64_t Arg = argc >= 2 ? atoi(argv[1]) : 10;
    if (errno == 0) {
        printf("Fact(%lu) = %lu\n", Arg, fact(Arg));
    } else {
        printf("Usage: 1 argument - factorial len\n");
        return 1;
    }
    return 0;
}
