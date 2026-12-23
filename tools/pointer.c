// Windows x64 diagnostic for the same game host. No files or global hooks.
// Build using x86_64-w64-mingw32-gcc -Os -Wall -Wextra -mwindows pointer.c -o pointer.exe -lgdi32
#define _WIN32_WINNT 0x0602
#include <windows.h>
#include <stdio.h>

static DWORD mode_error;
static BOOL mode_ok, raw_ok;
static unsigned down, up, raw_down, raw_up, pointer_down, pointer_up, info_ok, drag;

static LRESULT CALLBACK on_message(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_LBUTTONDOWN: down++; break;
    case WM_LBUTTONUP: up++; break;
    case WM_INPUT: {
        RAWINPUT data;
        UINT size = sizeof data;
        if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &data, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
            data.header.dwType == RIM_TYPEMOUSE) {
            raw_down += !!(data.data.mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN);
            raw_up += !!(data.data.mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP);
        }
        break;
    }
    case WM_POINTERDOWN:
    case WM_POINTERUP:
    case WM_POINTERUPDATE: {
        POINTER_INFO info;
        if (GetPointerInfo(GET_POINTERID_WPARAM(w), &info) && info.pointerType == PT_MOUSE) {
            info_ok++;
            if (msg == WM_POINTERUPDATE && (info.pointerFlags & POINTER_FLAG_FIRSTBUTTON) &&
                (info.pointerFlags & POINTER_FLAG_INCONTACT)) drag++;
        }
        if (msg == WM_POINTERDOWN) pointer_down++;
        if (msg == WM_POINTERUP) pointer_up++;
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        HFONT font = CreateFontW(-26, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                 FIXED_PITCH | FF_MODERN, L"Consolas");
        HGDIOBJ previous = SelectObject(dc, font);
        char buf[450];
        snprintf(buf, sizeof buf,
                 "WINDOWS INPUT CHECK    /    Press ESC to exit\n\n"
                 "EnableMouseInPointer   %s    Error %lu\n"
                 "RegisterRawInput       %s\n\n"
                 "Left mouse button       DOWN    UP\n"
                 "WM_LBUTTON              %4u    %4u\n"
                 "WM_INPUT                %4u    %4u\n"
                 "WM_POINTER              %4u    %4u\n\n"
                 "GetPointerInfo (mouse)  %4u     Drag %u",
                 mode_ok ? "OK" : "FAIL", mode_error, raw_ok ? "OK" : "FAIL", down, up,
                 raw_down, raw_up, pointer_down, pointer_up, info_ok, drag);
        RECT r = {30,30,1000,560};
        DrawTextA(dc, buf, -1, &r, DT_LEFT | DT_NOPREFIX);
        SelectObject(dc, previous);
        DeleteObject(font);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_KEYDOWN:
        if (w != VK_ESCAPE) return DefWindowProcW(hwnd,msg,w,l);
        DestroyWindow(hwnd);
        return 0;
    case WM_TIMER:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default: return DefWindowProcW(hwnd,msg,w,l);
    }
    InvalidateRect(hwnd, NULL, TRUE);
    return DefWindowProcW(hwnd,msg,w,l);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR args, int show)
{
    (void)previous; (void)args; (void)show;
    mode_ok = EnableMouseInPointer(TRUE);
    if (!mode_ok) mode_error = GetLastError();
    WNDCLASSW c = { .lpfnWndProc=on_message, .hInstance=instance, .hCursor=LoadCursorW(NULL,MAKEINTRESOURCEW(32512)),
                    .hbrBackground=(HBRUSH)(COLOR_WINDOW+1), .lpszClassName=L"UL_InputCheck" };
    if (!RegisterClassW(&c)) return 1;
    HWND h = CreateWindowW(c.lpszClassName,L"Unity Launcher - Mouse check",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,1024,570,NULL,NULL,instance,NULL);
    if (!h) return 2;
    RAWINPUTDEVICE mouse = {1,2,0,h};
    raw_ok = RegisterRawInputDevices(&mouse,1,sizeof mouse);
    if (!SetTimer(h,1,180000,NULL)) return 3;
    ShowWindow(h,SW_NORMAL);
    MSG msg;
    while (GetMessageW(&msg,NULL,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
