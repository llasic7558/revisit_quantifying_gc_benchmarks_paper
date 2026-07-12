#include "Tpcc.hpp"
namespace cpp_h2 {
void rng_random_string(Rng& rng, char* buf, int min_len, int max_len) {
    int len = rng_uniform(rng, min_len, max_len);
    for (int i = 0; i < len; i++) buf[i] = static_cast<char>('a' + rng_next_int(rng, 26));
    buf[len] = '\0';
}
void rng_random_zip(Rng& rng, char* buf) {
    for (int i = 0; i < 4; i++) buf[i] = static_cast<char>('0' + rng_next_int(rng, 10));
    buf[4]='1'; buf[5]='1'; buf[6]='1'; buf[7]='1'; buf[8]='1'; buf[9]='\0';
}
}  // namespace cpp_h2
