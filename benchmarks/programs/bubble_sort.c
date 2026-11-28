// Bubble-sorts 64 pseudo-random words. Exits with 1 if the result is not in
// ascending order, 2 if its sum differs from the input's, otherwise 0. Equal
// sums are a cheap consistency check, not proof that the result is a
// permutation of the input.
//
// The generator is xorshift32 (shifts and XOR only: RV32I has no multiply)
// seeded from a volatile, so the input is not known at compile time.

#define VALUE_COUNT 64

static volatile unsigned int seed = 0x12345678u;
static unsigned int values[VALUE_COUNT];

static unsigned int next_random(unsigned int* state) {
    unsigned int x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

int main(void) {
    unsigned int state = seed;
    unsigned int sum_before = 0;
    for (int index = 0; index < VALUE_COUNT; ++index) {
        values[index] = next_random(&state);
        sum_before += values[index];
    }

    for (int end = VALUE_COUNT - 1; end > 0; --end) {
        int swapped = 0;
        for (int index = 0; index < end; ++index) {
            if (values[index] > values[index + 1]) {
                const unsigned int larger = values[index];
                values[index] = values[index + 1];
                values[index + 1] = larger;
                swapped = 1;
            }
        }
        if (!swapped) {
            break;
        }
    }

    unsigned int sum_after = values[0];
    for (int index = 1; index < VALUE_COUNT; ++index) {
        if (values[index - 1] > values[index]) {
            return 1;
        }
        sum_after += values[index];
    }
    return sum_after == sum_before ? 0 : 2;
}
