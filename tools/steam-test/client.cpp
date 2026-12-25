// One test process per session, like the player. No Steam client or account needed.
#include <cassert>
#include "../../native/steam/client.cpp"

static uint64_t requests;
static bool subscribed, online;
static uint32_t activeApp = 123;
static const so_shim *registered;

extern "C" void so_register_fake_lib(const char *, const so_shim *table) {
    registered = table;
}

int Channel::wait(int expected, int) {
    assert(expected == Response && state == Request);
    Buffer query, reply;
    query.data.assign(data, data + length);
    query.Get();
    auto method = query.Get();
    reply.Put(0x484d534252);
    reply.Put(++requests);
    reply.Put(0);
    switch (method) {
    case 0:
        assert(query.String() == "SteamClient020");
        reply.Put(1);
        break;
    case M_SteamClient_CreateSteamPipe:
    case M_SteamClient_ConnectToGlobalUser:
    case M_SteamClient_GetISteamUtils:
    case M_SteamClient_GetISteamApps:
    case M_SteamClient_GetISteamUser:
    case M_SteamClient_ReleaseUser:
    case M_SteamClient_BReleaseSteamPipe:
        reply.Put(1);
        break;
    case M_SteamUtils_GetAppID: reply.Put(activeApp); break;
    case M_STEAMAPPS_BIsSubscribedApp: reply.Put(subscribed); break;
    case M_SteamUser_BLoggedOn: reply.Put(online); break;
    case M_STEAMREMOTESTORAGE_FileRead:
        assert(query.String() == "save");
        reply.Put(3);
        reply.Put(3);
        reply.Bytes("abc", 3);
        break;
    default: assert(false && "unexpected method forwarded");
    }
    length = reply.data.size();
    memcpy(data, reply.data.data(), length);
    return state = Response;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const std::string scenario = argv[1];
    subscribed = scenario != "unlicensed";
    online = scenario != "offline";
    if (scenario == "other-app") activeApp = 321;
    FILE *file = tmpfile();
    assert(file);
    int fd = fileno(file);
    assert(steam_native_connect(123, fd) != 0);
    assert(ftruncate(fd, sizeof(Channel)) == 0);
    auto *region = Channel::map(fd);
    assert(region);
    region->app = 123;
    assert(steam_native_connect(321, fd) != 0 && !registered && !requests);
    assert(steam_native_connect(123, fd) == 0 && registered == api);
    fclose(file);
    assert(begin() == (scenario == "read"));
    if (scenario == "read") {
        char bytes[3] = {};
        assert(readCloud(1, "save", bytes, 2) == 0);
        assert(readCloud(1, "save", bytes, 3) == 3 && !memcmp(bytes, "abc", 3));
        const auto before = requests;
        assert(!denyBatch(1) && !denyDelete(1, "save"));
        assert(denyWrite(1, "save", bytes, 3) == k_uAPICallInvalid);
        assert(before == requests);
    }
    steam_native_end();
    assert(region->state == Channel::Closed);
    munmap(region, sizeof(Channel));
}
