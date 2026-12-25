// The original IOThread waits for two or three events. The queue is owned
// entirely by the cooperative scheduler, so only the active worker consumes.
static struct {
    uint64_t handles;
    unsigned count;
} wait_sets[MAX_WORKERS + 1];

static int first_ready(unsigned worker) {
    for (unsigned i = 0; i < wait_sets[worker].count; ++i) {
        uint64_t h = rd64(wait_sets[worker].handles + i * 8);
        if (ready(h, worker)) return (int)i;
    }
    return -1;
}

// Guest threads share one host worker. Only restrict this worker to CPUs
// already allowed for it, and restore its original set on the next switch.
#include <sched.h>
static cpu_set_t initial_cpus;
static int cpus_known;
static unsigned active_mask;

static int set_worker_mask(unsigned mask) {
    if (active_mask == mask) return 1;
    if (!cpus_known) {
        if (sched_getaffinity(0, sizeof initial_cpus, &initial_cpus)) return 0;
        cpus_known = 1;
    }
    cpu_set_t cpus = initial_cpus;
    if (mask) {
        CPU_ZERO(&cpus);
        for (unsigned i = 0; i < GUEST_CPUS; ++i)
            if ((mask & (1u << i)) && CPU_ISSET(i, &initial_cpus)) CPU_SET(i, &cpus);
    }
    if (sched_setaffinity(0, sizeof cpus, &cpus)) return 0;
    active_mask = mask;
    return 1;
}

static void set_guest_affinity(CPU *c, int id) {
    unsigned wanted = A1 & GUEST_MASK;
    unsigned allowed = 0;
    if (id >= 0 && wanted && set_worker_mask(wanted)) {
        cpu_set_t actual;
        if (!sched_getaffinity(0, sizeof actual, &actual))
            for (unsigned i = 0; i < GUEST_CPUS; ++i)
                if (CPU_ISSET(i, &actual)) allowed |= 1u << i;
        if (!allowed || (allowed & ~wanted)) allowed = 0;
        if (id != (int)active_worker || !allowed) {
            if (!set_worker_mask(workers[active_worker].affinity))
                boot_stop(BAD_STATE, "restore CPU mask", c->fn, active_worker);
        }
    }
    if (c->fn-gmod_aksoundengine.base < gmod_aksoundengine.size)
        fprintf(stderr, "ORI Wwise affinity mask=%llx available=%x applied=%x worker=%d\n",
                (unsigned long long)A1, GUEST_MASK, allowed, id);
    if (!allowed) {
        state.last_error = 87;
        RET(0);
        return;
    }
    unsigned old = workers[id].affinity;
    workers[id].affinity = allowed;
    RET(old ? old : GUEST_MASK);
}
