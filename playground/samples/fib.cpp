#include <cassert>

int fib(int N) {
    if (N <= 1) return 1;
    return fib(N-1) + fib(N-2);
}

