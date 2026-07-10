#include <stdio.h>

static void func(int X) {
    if (X) {
        printf("Hello, world!\n");
    } else {
        printf("Hell, world!\n");
    }
}

int main(void) {
    func(1);
    return 0;
}
