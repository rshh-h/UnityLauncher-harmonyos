#include <assert.h>
#include "../native/player/refresh.h"

int main(void)
{
    // A foreground request may arrive long before Unity's first successful swap.
    assert(refresh_target_hz(120, 0) == 0);
    assert(refresh_target_hz(120, 1) == 120);
    assert(refresh_target_hz(0, 1) == 0);
    assert(refresh_target_hz(90, 2) == 90);

    struct refresh_filter f = {.stable = 60};
    assert(refresh_observe(&f, 120) == 60);
    assert(refresh_observe(&f, 0) == 60);
    assert(refresh_observe(&f, 120) == 60);
    assert(refresh_observe(&f, 120) == 120);
    assert(refresh_observe(&f, 60) == 120);
    assert(refresh_observe(&f, 120) == 120);
    assert(refresh_observe(&f, 60) == 120);
    assert(refresh_observe(&f, 60) == 60);
    assert(refresh_observe(&f, 90) == 60);
    assert(refresh_observe(&f, 90) == 90);
    assert(refresh_observe(&f, 0) == 90);
    assert(refresh_observe(&f, 0) == 90);
}
