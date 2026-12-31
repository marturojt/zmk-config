#include <assert.h>
#include "../boards/shields/corne_status/widgets/guard.h"

static struct clear_guard hold(uint32_t start) {
    return (struct clear_guard){.armed = true, .profile = 1, .start_ms = start};
}
int main(void) {
    struct clear_guard g = hold(0);
    for (int t = 0; t < 5000; t++) {
        assert(guard_step(&g, t, 1, true, true) == (t < 1000 ? 0 : 5 - t / 1000));
    }
    assert(guard_step(&g, 5000, 1, true, true) == -1);
    assert(guard_step(&g, 5100, 1, true, true) == 0);
    for (int i = 0; i < 3; i++) {
        g = hold(0);
        assert(guard_step(&g, 4999, i != 0, i != 1, i != 2) == 0);
        assert(!g.armed);
        assert(guard_step(&g, 6000, 1, true, true) == 0);
    }
    g = hold(UINT32_MAX - 999);
    assert(guard_step(&g, 3999, 1, true, true) == 1);
    assert(guard_step(&g, 4000, 1, true, true) == -1);
}
