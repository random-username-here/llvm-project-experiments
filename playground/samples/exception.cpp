// for some reason clang++ with gcc's libstdc++ has problem
#include <stdexcept>

int main() {
    throw std::runtime_error("hello, exceptions!");
}
