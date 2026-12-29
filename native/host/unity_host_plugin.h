#pragma once

// Optional signed host library, loaded only in the game child. Tables are
// null-terminated pairs of (const char *name, void *address), valid until exit.
// The channel is borrowed for this process lifetime. -1 means local only.
typedef void (*UnityBindLibrary)(const char *name, const void *table);
typedef int (*UnityHostPluginV1)(UnityBindLibrary bind, int channel);
