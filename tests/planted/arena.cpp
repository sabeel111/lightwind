// Planted bug: uses arena memory after rewinding past it.
#include "core/memory.h"
int main() {
    lw::Budget b;
    b.limit = 1 << 20;
    lw::Arena a;
    if (!lw::arena_create(&a, &b, "planted", 1 << 20))
        return 2;
    auto *p = static_cast<int *>(lw::arena_push(&a, 64, 16));
    *p = 1;
    lw::arena_rewind(&a, 0);
    return *p == 12345;
}
