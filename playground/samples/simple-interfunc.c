#include <stdio.h>

static int divides(int A, int B) {
    return A % B == 0;
}

static int check(int N) {  
    return divides(N, 3) && divides(N+4, 13);
}

int main(void) {
    int N;
    scanf("%d", &N);
    printf("%s\n", check(N) ? "YES" : "NO");
    return 0;
}
