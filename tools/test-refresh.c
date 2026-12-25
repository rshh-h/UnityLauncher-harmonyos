#include <assert.h>
#include "../native/player/refresh.h"

int main(void)
{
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
