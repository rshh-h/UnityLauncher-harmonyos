#include "unity_host_plugin.h"
#include "steamstub.h"

extern const so_shim plugstub_csteamworks[];
static UnityBindLibrary register_library;

// PortMaster's standalone registration function also references this symbol.
void so_register_fake_lib(const char *name, const so_shim *table)
{
    register_library(name, table);
}

__attribute__((visibility("default")))
int unity_host_plugin_v1(UnityBindLibrary bind, int channel)
{
    if (channel != -1) return -1;
    register_library = bind;
    bind("CSteamworks", plugstub_csteamworks);
    bind("libCSteamworks.so", plugstub_csteamworks);
    const so_shim *api = steamstub_table();
    bind("steam_api", api);
    bind("libsteam_api.so", api);
    bind("steam_api64", api);
    bind("libsteam_api64.so", api);
    return 0;
}
