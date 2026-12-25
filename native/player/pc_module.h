#pragma once
#include <native_window/external_window.h>
#include <stdatomic.h>

// pc_start_v1 is exported by the matching ARM64 module in the signed HAP.
// A module validates the staged files, runs on the child thread and polls
// the existing input queue at frame boundaries. Key codes follow GameInput.
typedef void (*pc_input_fn)(int pointer, int action, int code, int x, int y);
typedef void (*pc_poll_fn)(int width, int height, pc_input_fn dispatch);
typedef const char *(*pc_start_fn)(const char *data, OHNativeWindow *window, const atomic_bool *closing, pc_poll_fn poll);

void pc_input_poll(int width, int height, pc_input_fn dispatch);
