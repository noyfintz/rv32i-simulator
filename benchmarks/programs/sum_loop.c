// Sums 1..1000 in a loop. Exits with 0 if the sum is correct.
//
// The bound is read from a volatile, and the empty asm makes sum opaque on
// every iteration; otherwise clang replaces the loop with n(n+1)/2, which
// needs a multiply (absent from RV32I) and removes the workload.

static volatile unsigned int count = 1000;

int main(void) {
    const unsigned int limit = count;
    unsigned int sum = 0;
    for (unsigned int value = 1; value <= limit; ++value) {
        sum += value;
        __asm__ volatile("" : "+r"(sum));
    }
    return sum == 500500u ? 0 : 1;
}
