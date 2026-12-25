#include "../native/player/game_display.h"
#include <assert.h>
#include <math.h>

int main(void)
{
    struct pixels screen = {3120, 2080}, hd = {1920, 1080}, classic = {800, 600};
    float x = 1560, y = 1040;
    assert(map_pointer(screen, hd, 1, &x, &y));
    assert(x == 960 && y == 540);
    x = 500; y = 160;
    assert(!map_pointer(screen, hd, 1, &x, &y) && y == 0);
    x = 500; y = 2000;
    assert(!map_pointer(screen, hd, 1, &x, &y) && y == 1079);
    x = 100; y = 1040;
    assert(!map_pointer(screen, classic, 1, &x, &y) && x == 0);
    x = 1560; y = 1040;
    assert(map_pointer(screen, classic, 1, &x, &y));
    assert(fabsf(x - 400) < 0.01f && fabsf(y - 300) < 0.01f);
    x = 0; y = 0;
    assert(map_pointer(screen, classic, 0, &x, &y) && x == 0 && y == 0);
    return 0;
}
