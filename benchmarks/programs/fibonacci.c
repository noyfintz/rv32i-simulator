// Computes fibonacci(20) by naive recursion (call- and stack-heavy).
// Exits with 0 if the result is correct.

static volatile unsigned int input = 20;

__attribute__((noinline)) static unsigned int fibonacci(const unsigned int n) {
    return n < 2 ? n : fibonacci(n - 1) + fibonacci(n - 2);
}

int main(void) {
    return fibonacci(input) == 6765u ? 0 : 1;
}
