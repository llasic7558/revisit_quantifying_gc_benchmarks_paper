#include "rng.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    FILE *f = fopen("golden/java_random_seed42.txt", "r");
    if (!f) { perror("golden/java_random_seed42.txt"); return 2; }

    JavaRandom r;
    rng_seed(&r, 42);

    char line[64];
    int idx = 0, fail = 0;
    while (fgets(line, sizeof(line), f)) {
        double expected = strtod(line, NULL);
        double got      = rng_next_double(&r);
        if (memcmp(&expected, &got, sizeof(double)) != 0) {
            fprintf(stderr, "[%d] expected=%a got=%a (bits differ)\n",
                    idx, expected, got);
            fail++;
            if (fail > 5) { fprintf(stderr, "...too many failures, abort\n"); return 1; }
        }
        idx++;
    }
    fclose(f);
    if (fail) return 1;
    printf("rng: %d values bit-identical to Java new Random(42).nextDouble()\n", idx);
    return 0;
}
