#pragma once

// Optional signed host library, loaded only in the game child. Tables are
// null-terminated pairs of (const char *name, void *address), valid until exit.
// The channel is borrowed for this process lifetime. A nonnegative FD selects
// libunity_platform_plugin.so. Only the local provider libunity_host_plugin.so gets -1.
typedef void (*UnityBindLibrary)(const char *name, const void *table);
typedef int (*UnityHostPluginV1)(UnityBindLibrary bind, int channel);
