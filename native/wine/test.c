/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Standalone input test. No windows, input injection, files or Steam client.
 * check.py includes Wine's patched functions with the following OS boundaries. */
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "windef.h"
#include "winbase.h"
#include "winuser.h"

static _Thread_local struct user_thread_info {
    POINTER_INFO mouse_pointer;
    BOOL in_mouse_pointer;
    LONG WowTebOffset;
    DWORD error;
} test_thread;
#define get_user_thread_info() (&test_thread)
#define NtCurrentTeb() (&test_thread)
#define RtlSetLastWin32Error(e) (test_thread.error = (e))
/* Only valid buffers and NULL are used in this harness. */
#define __TRY if (1)
#define __EXCEPT else
#define __ENDTRY
#define NtQueryPerformanceCounter(p,f) ((p)->QuadPart = 360)
#define get_dpi_for_window(hwnd) 192

static const HWND target = (HWND)0x10080;
static HWND capture;
static UINT delivered, accepted, style;
static INT hit = HTCLIENT;
static BOOL consume, nested;
static MSG last;
static POINTER_INFO info;

#define NtUserGetGUIThreadInfo(id,p) ((p)->hwndActive = target, (p)->flags = 0, (p)->hwndCapture = capture)
#define window_from_point(hwnd,pt,p) (*(p) = hit, target)
#define get_window_relative(hwnd,what) ((void)(hwnd), (HWND)0)
#define is_current_thread_window(hwnd) ((hwnd) == target)
#define point_phys_to_win_dpi(hwnd,p) ((POINT){ (p).x / 2, (p).y / 2 })
#define set_thread_dpi_awareness_context(ctx) ((void)0)
#define screen_to_client(hwnd,p) ((p)->x -= 10, (p)->y -= 10)
#define check_hwnd_filter(msg,filter) (!(filter) || (msg)->hwnd == (filter))
#define get_class_long(hwnd,idx,ansi) style
#define get_system_metrics(idx) 10
#define NtUserGetDoubleClickTime() 300
#define accept_hardware_message(id) (++accepted)
#define call_hooks(which,event,w,l,size) ((void)(l), (which) == WH_MOUSE && consume)
#define send_parent_notify(hwnd,msg,id,pt) ((void)0)
#define NtUserGetAncestor(hwnd,what) (hwnd)
#define get_window_long(hwnd,idx) 0
#define set_foreground_window(hwnd,force) TRUE
#define WARN(...) ((void)0)

static LRESULT send_message(HWND hwnd, UINT msg, WPARAM w, LPARAM l);
#include "selected.inc"

static LRESULT send_message(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
    POINTER_INFO outer, restored;
    if (msg != WM_POINTERUPDATE && msg != WM_POINTERDOWN && msg != WM_POINTERUP) return 0;
    assert(hwnd == target && GET_POINTERID_WPARAM(w) == 1);
    assert(GetPointerInfo(1, &info));
    assert(info.hwndTarget == target && info.pointerType == PT_MOUSE && info.pointerId == 1);
    assert(info.frameId && info.PerformanceCount && info.historyCount == 1);
    assert(HIWORD(w) == LOWORD(info.pointerFlags));
    assert((SHORT)LOWORD(l) == info.ptPixelLocation.x && (SHORT)HIWORD(l) == info.ptPixelLocation.y);
    last = (MSG){ .hwnd = hwnd, .message = msg, .wParam = w, .lParam = l };
    ++delivered;
    if (nested) {
        MSG other = { .message = WM_MOUSEMOVE, .pt = {20, 30}, .hwnd = target };
        nested = FALSE;
        outer = info;
        send_mouse_pointer(&other, other.pt, 0);
        assert(GetPointerInfo(1, &restored));
        assert(info.frameId != outer.frameId && restored.frameId == outer.frameId);
        assert(restored.ptPixelLocation.x == outer.ptPixelLocation.x);
    }
    return 0;
}

static MSG event(UINT type, WPARAM keys)
{
    return (MSG){ .hwnd = target, .message = type, .wParam = keys, .pt = {-120, 88}, .time = 1500 };
}

static void dispatch(UINT type, WPARAM keys, UINT expected, UINT change)
{
    MSG msg = event(type, keys);
    UINT before = delivered;
    assert(process_mouse_message(&msg, 10, 0, NULL, 0, ~0u, TRUE));
    assert(delivered == before + 1 && last.message == expected);
    assert(info.ButtonChangeType == change && info.dwTime == 1500);
    assert(info.ptPixelLocation.x == -120 && info.ptPixelLocation.y == 88);
    assert((SHORT)LOWORD(msg.lParam) == -70 && (SHORT)HIWORD(msg.lParam) == 34);
    assert(msg.message == type && msg.wParam == keys);
}

static void *check_other_thread(void *unused)
{
    POINTER_INFO value;
    assert(NtUserIsMouseInPointerEnabled());
    assert(!GetPointerInfo(1, &value) && test_thread.error == ERROR_INVALID_PARAMETER);
    return NULL;
}

static void check_filters(void)
{
    MSG msg = event(WM_LBUTTONDOWN, MK_LBUTTON);
    assert(process_mouse_message(&msg, 1, 0, NULL, 0, ~0u, FALSE));
    assert(!delivered && !accepted);
    msg = event(WM_LBUTTONDOWN, MK_LBUTTON);
    assert(!process_mouse_message(&msg, 1, 0, NULL, WM_MOUSEMOVE, WM_MOUSEMOVE, TRUE));
    assert(!delivered && !accepted);
    msg = event(WM_MOUSEMOVE, 0);
    assert(process_mouse_message(&msg, 1, 0xff515780, NULL, 0, ~0u, TRUE));
    consume = TRUE;
    msg = event(WM_MOUSEMOVE, 0);
    assert(!process_mouse_message(&msg, 2, 0, NULL, 0, ~0u, TRUE));
    consume = FALSE;
    hit = HTCAPTION;
    msg = event(WM_LBUTTONDOWN, MK_LBUTTON);
    assert(process_mouse_message(&msg, 3, 0, NULL, 0, ~0u, TRUE));
    hit = HTCLIENT;
    assert(!delivered && accepted == 3);
}

int main(int argc, char **argv)
{
    BOOL enabled;
    pthread_t other;
    MSG msg;
    UINT32 count = 1;
    POINTER_INFO value;
    assert(argc == 2 && (!strcmp(argv[1], "on") || !strcmp(argv[1], "off")));
    enabled = !strcmp(argv[1], "on");
    assert(!NtUserIsMouseInPointerEnabled());
    assert(NtUserEnableMouseInPointer(enabled) && NtUserEnableMouseInPointer(enabled));
    assert(!NtUserEnableMouseInPointer(!enabled) && test_thread.error == ERROR_ACCESS_DENIED);
    assert(NtUserIsMouseInPointerEnabled() == enabled);
    assert(!GetPointerInfo(1, &value));
    check_filters();
    if (!enabled) {
        msg = event(WM_LBUTTONDOWN, MK_LBUTTON);
        assert(process_mouse_message(&msg, 4, 0, NULL, 0, ~0u, TRUE));
        assert(!delivered && msg.message == WM_LBUTTONDOWN && !GetPointerInfo(1, &value));
        puts("PASS disabled: original mouse path only");
        return 0;
    }
    dispatch(WM_MOUSEMOVE, 0, WM_POINTERUPDATE, POINTER_CHANGE_NONE);
    assert(!(info.pointerFlags & POINTER_FLAG_INCONTACT));
    dispatch(WM_LBUTTONDOWN, MK_LBUTTON, WM_POINTERDOWN, POINTER_CHANGE_FIRSTBUTTON_DOWN);
    capture = target;
    dispatch(WM_MOUSEMOVE, MK_LBUTTON | MK_SHIFT, WM_POINTERUPDATE, POINTER_CHANGE_NONE);
    assert(info.dwKeyStates == POINTER_MOD_SHIFT && IS_POINTER_INCONTACT_WPARAM(last.wParam));
    assert(IS_POINTER_FIRSTBUTTON_WPARAM(last.wParam));
    dispatch(WM_LBUTTONUP, 0, WM_POINTERUP, POINTER_CHANGE_FIRSTBUTTON_UP);
    assert(!(info.pointerFlags & POINTER_FLAG_INCONTACT));
    capture = NULL;
    dispatch(WM_RBUTTONDOWN, MK_RBUTTON, WM_POINTERDOWN, POINTER_CHANGE_SECONDBUTTON_DOWN);
    dispatch(WM_LBUTTONDOWN, MK_LBUTTON | MK_RBUTTON, WM_POINTERUPDATE, POINTER_CHANGE_FIRSTBUTTON_DOWN);
    dispatch(WM_LBUTTONUP, MK_RBUTTON, WM_POINTERUPDATE, POINTER_CHANGE_FIRSTBUTTON_UP);
    assert(IS_POINTER_SECONDBUTTON_WPARAM(last.wParam) && IS_POINTER_INCONTACT_WPARAM(last.wParam));
    dispatch(WM_RBUTTONUP, 0, WM_POINTERUP, POINTER_CHANGE_SECONDBUTTON_UP);
    dispatch(WM_MBUTTONDOWN, MK_MBUTTON, WM_POINTERDOWN, POINTER_CHANGE_THIRDBUTTON_DOWN);
    dispatch(WM_MBUTTONUP, 0, WM_POINTERUP, POINTER_CHANGE_THIRDBUTTON_UP);
    dispatch(WM_XBUTTONDOWN, MAKEWPARAM(MK_XBUTTON1, XBUTTON1), WM_POINTERDOWN, POINTER_CHANGE_FOURTHBUTTON_DOWN);
    dispatch(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), WM_POINTERUP, POINTER_CHANGE_FOURTHBUTTON_UP);
    dispatch(WM_XBUTTONDOWN, MAKEWPARAM(MK_XBUTTON2, XBUTTON2), WM_POINTERDOWN, POINTER_CHANGE_FIFTHBUTTON_DOWN);
    dispatch(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), WM_POINTERUP, POINTER_CHANGE_FIFTHBUTTON_UP);
    assert(!GetPointerInfo(0, &value) && !GetPointerInfo(2, &value) && !GetPointerInfo(1, NULL));
    assert(!NtUserGetPointerInfoList(1, PT_POINTER, 0, 0, sizeof(value)-1, &count, &count, &value));
    assert(!pthread_create(&other, NULL, check_other_thread, NULL));
    assert(!pthread_join(other, NULL));
    assert(GetPointerInfo(1, &value) && value.frameId == info.frameId);
    nested = TRUE;
    msg = event(WM_MOUSEMOVE, 0);
    assert(process_mouse_message(&msg, 11, 0, NULL, 0, ~0u, TRUE));
    assert(!nested && delivered == 16);
    printf("PASS enabled: %u pointer messages, drag, chords, filters, isolated threads, nesting\n", delivered);
    return 0;
}
