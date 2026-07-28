#include <iostream>
#include <string_view>

static void log(std::string_view Str) {
    std::cout << Str << '\n';
}

int main() {
    log("Hello world!");
    return 0;
}
