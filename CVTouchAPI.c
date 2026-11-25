/*
 * CVTouchAPI shim for TopStar1.
 *
 * The game loads this DLL by name and treats a successful CVTRegister /
 * CVTGetDeviceCount / CVTGetDevDetail / CVTStartDevice sequence as NexioOpen.
 * Touch points arrive through the callback stored at registration+0x10.
 * Each point is 0x14 bytes; WORD x is at +0x0A and WORD y at +0x0C.
 * The game divides those words by 32767 and multiplies by its own width/height.
 * The input object is 0x378 bytes and stores at most 4 points at +0x358.
 *
 * hid.dll is not used. Client.exe loads "hid.dll" only for the USB token
 * (HID\Vid_0471&Pid_485e). That name is a Known DLL, so a copy beside the
 * exe is never mapped.
 */

#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0602
#include <windows.h>
#include <mmsystem.h>
#include <tlhelp32.h>

#define MAX_POINTS 4
#define POINT_STRIDE 0x14
#define RAW_MAX 32767

/* A tap must become a click immediately. Press-and-hold turns the first tap into a gesture. */
#define TABLET_DISABLE_PRESSANDHOLD 0x00000001
#define TABLET_DISABLE_PENTAPFEEDBACK 0x00000008
#define TABLET_DISABLE_PENBARRELFEEDBACK 0x00000010
#define TABLET_DISABLE_FLICKS 0x00010000
#define TABLET_DISABLE_FLICKFALLBACKKEYS 0x00100000
#ifndef GID_PRESSANDHOLD
#define GID_PRESSANDHOLD 7
#define GC_PRESSANDHOLD 0x00000001
#endif

typedef void (__cdecl *TouchCb)(const unsigned char *points, int count, void *user);

static HMODULE g_module;
static CRITICAL_SECTION g_lock;
static HANDLE g_thread;
static volatile LONG g_stop;
static volatile LONG g_registered;
static volatile TouchCb g_cb;
static volatile void *g_user;
#define MAX_MSG_HOOKS 64

static HWND g_hwnd;
static HWND g_logged_hwnd;
static HHOOK g_msg_hooks[MAX_MSG_HOOKS];
static DWORD g_msg_threads[MAX_MSG_HOOKS];
static int g_msg_count;
static HHOOK g_ll_hook;
static WNDPROC g_prev_proc;
static int g_last_count;
static int g_logged_point;
static int g_logged_msg;
static volatile LONG g_in_ll;
static volatile LONG g_button;
static volatile LONG g_have_point;
static POINT g_point;
static DWORD g_touch_until;
static char g_ll_log[128];
static volatile LONG g_ll_log_ready;
static DWORD g_scan_tick;

static BOOL CALLBACK find_window(HWND hwnd, LPARAM param);

typedef struct Slot {
    int id;
    int down;
    POINT screen;
} Slot;

static Slot g_slots[MAX_POINTS];

static void log_line(const char *text)
{
    char path[MAX_PATH];
    DWORD n;
    HANDLE file;

    n = GetModuleFileNameA(g_module, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return;
    while (n > 0 && path[n - 1] != '\\' && path[n - 1] != '/')
        n--;
    if (n + 12 >= MAX_PATH)
        return;
    lstrcpyA(path + n, "wintouch.log");
    file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return;
    WriteFile(file, text, lstrlenA(text), &n, NULL);
    WriteFile(file, "\r\n", 2, &n, NULL);
    CloseHandle(file);
}

static int clamp_raw(int value)
{
    if (value < 0)
        return 0;
    if (value > RAW_MAX)
        return RAW_MAX;
    return value;
}

static void write_point(unsigned char *point, POINT screen)
{
    POINT client;
    RECT rect;
    int width;
    int height;
    int x;
    int y;

    client = screen;
    if (g_hwnd)
        ScreenToClient(g_hwnd, &client);
    SetRectEmpty(&rect);
    if (g_hwnd)
        GetClientRect(g_hwnd, &rect);
    width = rect.right > 1 ? rect.right : 1;
    height = rect.bottom > 1 ? rect.bottom : 1;
    x = clamp_raw((int)(((__int64)client.x * RAW_MAX) / width));
    y = clamp_raw((int)(((__int64)client.y * RAW_MAX) / height));
    ZeroMemory(point, POINT_STRIDE);
    *(unsigned short *)(point + 0x0A) = (unsigned short)x;
    *(unsigned short *)(point + 0x0C) = (unsigned short)y;
}

static void set_slot(int id, int down, POINT screen)
{
    int i;
    int free_slot;

    free_slot = -1;
    for (i = 0; i < MAX_POINTS; i++) {
        if (g_slots[i].id == id) {
            g_slots[i].down = down;
            g_slots[i].screen = screen;
            if (!down)
                g_slots[i].id = 0;
            return;
        }
        if (g_slots[i].id == 0 && free_slot < 0)
            free_slot = i;
    }
    if (down && free_slot >= 0) {
        g_slots[free_slot].id = id;
        g_slots[free_slot].down = 1;
        g_slots[free_slot].screen = screen;
    }
}

static int find_slot(int id)
{
    int i;

    for (i = 0; i < MAX_POINTS; i++) {
        if (g_slots[i].id == id)
            return i;
    }
    return -1;
}

static int pointer_down(void)
{
    int i;

    for (i = 0; i < MAX_POINTS; i++) {
        if (g_slots[i].id > 0 && g_slots[i].down)
            return 1;
    }
    return 0;
}

static void note_msg(const char *kind, HWND hwnd)
{
    char text[128];
    char class_name[64];

    if (g_logged_msg)
        return;
    g_logged_msg = 1;
    class_name[0] = 0;
    GetClassNameA(hwnd, class_name, 64);
    wsprintfA(text, "input %s hwnd=%p class=%s", kind, hwnd, class_name);
    log_line(text);
}

static void block_gestures(HWND hwnd)
{
    GESTURECONFIG gc;

    /* TopStar2 swallows the gesture so the first tap is the click, not a hold. */
    gc.dwID = 0;
    gc.dwWant = 0;
    gc.dwBlock = GC_ALLGESTURES;
    SetGestureConfig(hwnd, 0, 1, &gc, sizeof(gc));
    gc.dwID = GID_PRESSANDHOLD;
    gc.dwBlock = GC_PRESSANDHOLD;
    SetGestureConfig(hwnd, 0, 1, &gc, sizeof(gc));
    gc.dwID = GID_PAN;
    gc.dwBlock = GC_PAN | GC_PAN_WITH_SINGLE_FINGER_VERTICALLY |
        GC_PAN_WITH_SINGLE_FINGER_HORIZONTALLY | GC_PAN_WITH_GUTTER | GC_PAN_WITH_INERTIA;
    SetGestureConfig(hwnd, 0, 1, &gc, sizeof(gc));
}

static void remember_contact(int id, int down, POINT screen)
{
    EnterCriticalSection(&g_lock);
    if (id > 0)
        set_slot(-1, 0, screen);
    else if (pointer_down()) {
        if (!down)
            set_slot(-1, 0, screen);
        LeaveCriticalSection(&g_lock);
        return;
    }
    set_slot(id, down, screen);
    LeaveCriticalSection(&g_lock);
}

static void on_pointer(const MSG *msg)
{
    POINTER_INFO frame[MAX_POINTS];
    POINTER_INFO one;
    UINT32 count;
    UINT id;
    UINT32 i;
    int up;

    id = GET_POINTERID_WPARAM(msg->wParam);
    up = msg->message == WM_POINTERUP;
    note_msg("pointer", msg->hwnd);
    count = MAX_POINTS;
    if (!GetPointerFrameInfo(id, &count, frame)) {
        if (!GetPointerInfo(id, &one) || one.pointerType == PT_MOUSE)
            return;
        remember_contact(id == 0 ? 1 : (int)id,
            !up && (one.pointerFlags & POINTER_FLAG_INCONTACT) != 0,
            one.ptPixelLocation);
        return;
    }
    if (count > MAX_POINTS)
        count = MAX_POINTS;
    EnterCriticalSection(&g_lock);
    for (i = 0; i < count; i++) {
        int pid;
        int down;

        if (frame[i].pointerType == PT_MOUSE)
            continue;
        pid = (int)frame[i].pointerId;
        if (pid <= 0)
            pid = 1;
        /* A stationary hold often updates without INCONTACT. Only an up ends it.
           Dropping the slot for one frame makes the game see count 0 and miss. */
        down = 1;
        if ((up && pid == (int)id) || (frame[i].pointerFlags & (POINTER_FLAG_UP | POINTER_FLAG_CANCELED)))
            down = 0;
        else if ((frame[i].pointerFlags & POINTER_FLAG_INCONTACT) == 0 && find_slot(pid) < 0)
            continue;
        set_slot(pid, down, frame[i].ptPixelLocation);
    }
    if (up)
        set_slot(id == 0 ? 1 : (int)id, 0, frame[0].ptPixelLocation);
    LeaveCriticalSection(&g_lock);
}

static void on_mouse(const MSG *msg)
{
    POINT client;
    POINT screen;
    int down;

    if (msg->message == WM_LBUTTONUP)
        down = 0;
    else if (msg->message == WM_LBUTTONDOWN || msg->message == WM_LBUTTONDBLCLK)
        down = 1;
    else if (msg->message == WM_MOUSEMOVE)
        down = (msg->wParam & MK_LBUTTON) ? 1 : 0;
    else
        return;
    client.x = (short)LOWORD(msg->lParam);
    client.y = (short)HIWORD(msg->lParam);
    screen = client;
    ClientToScreen(msg->hwnd, &screen);
    if (msg->message != WM_MOUSEMOVE)
        note_msg(down ? "mouse-down" : "mouse-up", msg->hwnd);
    remember_contact(-1, down, screen);
}

static void on_touch(HWND hwnd, WPARAM wparam, LPARAM lparam)
{
    UINT count;
    HTOUCHINPUT handle;
    TOUCHINPUT inputs[MAX_POINTS];
    UINT i;
    UINT got;

    count = LOWORD(wparam);
    handle = (HTOUCHINPUT)lparam;
    got = 0;
    if (count > MAX_POINTS)
        count = MAX_POINTS;
    if (count > 0 && handle && GetTouchInputInfo(handle, count, inputs, sizeof(TOUCHINPUT)))
        got = count;
    note_msg("touch", hwnd);
    for (i = 0; i < got; i++) {
        POINT screen;
        int down;
        int id;

        screen.x = inputs[i].x / 100;
        screen.y = inputs[i].y / 100;
        down = (inputs[i].dwFlags & TOUCHEVENTF_UP) == 0;
        id = (int)inputs[i].dwID;
        if (id <= 0)
            id = (int)i + 1;
        remember_contact(id, down, screen);
    }
}

static LRESULT CALLBACK game_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    if (msg == WM_GESTURENOTIFY) {
        block_gestures(hwnd);
        note_msg("gesture-off", hwnd);
    } else if (msg == WM_GESTURE) {
        CloseGestureInfoHandle((HGESTUREINFO)lparam);
        return 0;
    } else if (msg == WM_TOUCH) {
        on_touch(hwnd, wparam, lparam);
    }
    return CallWindowProcW(g_prev_proc, hwnd, msg, wparam, lparam);
}

static void install_subclass(HWND hwnd)
{
    LONG_PTR prev;
    char text[160];
    char class_name[64];

    if (g_prev_proc || !hwnd)
        return;
    prev = SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)game_proc);
    if (!prev)
        return;
    g_prev_proc = (WNDPROC)prev;
    g_hwnd = hwnd;
    block_gestures(hwnd);
    if (!RegisterPointerInputTarget(hwnd, PT_TOUCH)) {
        wsprintfA(text, "pointer target failed err=%lu", GetLastError());
        log_line(text);
    }
    SetPropW(hwnd, L"MicrosoftTabletPenServiceProperty", (HANDLE)(ULONG_PTR)(
        TABLET_DISABLE_PRESSANDHOLD | TABLET_DISABLE_PENTAPFEEDBACK |
        TABLET_DISABLE_PENBARRELFEEDBACK | TABLET_DISABLE_FLICKS |
        TABLET_DISABLE_FLICKFALLBACKKEYS));
    class_name[0] = 0;
    GetClassNameA(hwnd, class_name, 64);
    wsprintfA(text, "subclass hwnd=%p class=%s", hwnd, class_name);
    log_line(text);
}

static LRESULT CALLBACK getmsg_hook(int code, WPARAM wparam, LPARAM lparam)
{
    if (code == HC_ACTION && wparam == PM_REMOVE) {
        MSG *msg = (MSG *)lparam;
        HWND root = GetAncestor(msg->hwnd, GA_ROOT);
        DWORD pid = 0;

        if (root)
            GetWindowThreadProcessId(root, &pid);
        if (pid == GetCurrentProcessId()) {
            if (!g_prev_proc)
                install_subclass(root);
            if (msg->message == WM_GESTURENOTIFY)
                block_gestures(msg->hwnd);
            else if (msg->message == WM_GESTURE) {
                CloseGestureInfoHandle((HGESTUREINFO)msg->lParam);
                msg->message = WM_NULL;
            } else if (msg->message == WM_POINTERDOWN || msg->message == WM_POINTERUPDATE || msg->message == WM_POINTERUP)
                on_pointer(msg);
            else if (msg->message == WM_LBUTTONDOWN || msg->message == WM_LBUTTONDBLCLK
                || msg->message == WM_LBUTTONUP || msg->message == WM_MOUSEMOVE)
                on_mouse(msg);
            else if (msg->message == WM_TOUCH)
                on_touch(msg->hwnd, msg->wParam, msg->lParam);
        }
    }
    return CallNextHookEx(NULL, code, wparam, lparam);
}

static LRESULT CALLBACK ll_mouse(int code, WPARAM wparam, LPARAM lparam)
{
    if (code == HC_ACTION && !g_in_ll) {
        MSLLHOOKSTRUCT *info = (MSLLHOOKSTRUCT *)lparam;
        int touch = ((ULONG_PTR)info->dwExtraInfo & 0xFFFFFF00) == 0xFF515700;
        int seen = 0;

        g_in_ll = 1;
        /* Right button is the press-and-hold gesture. It must not end the finger. */
        if (wparam == WM_LBUTTONDOWN || wparam == WM_LBUTTONDBLCLK) {
            g_button = 1;
            g_point = info->pt;
            g_have_point = 1;
            g_touch_until = GetTickCount() + 80;
            SetCursorPos(info->pt.x, info->pt.y);
            seen = 1;
        } else if (wparam == WM_LBUTTONUP) {
            g_button = 0;
            g_point = info->pt;
            g_have_point = 1;
            g_touch_until = GetTickCount() + 80;
            seen = 1;
        } else if (wparam == WM_MOUSEMOVE) {
            g_point = info->pt;
            g_have_point = 1;
            if (touch || g_button)
                g_touch_until = GetTickCount() + 500;
            seen = 1;
        }
        if (seen && !g_logged_msg) {
            g_logged_msg = 1;
            wsprintfA(g_ll_log, "ll msg=%u xy=%ld,%ld extra=%lx",
                (unsigned)wparam, info->pt.x, info->pt.y, (unsigned long)info->dwExtraInfo);
            g_ll_log_ready = 1;
        }
        g_in_ll = 0;
    }
    return CallNextHookEx(NULL, code, wparam, lparam);
}

static void hook_process_threads(void)
{
    HANDLE snap;
    THREADENTRY32 entry;

    snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return;
    entry.dwSize = sizeof(entry);
    if (Thread32First(snap, &entry)) {
        do {
            int i;
            int known;

            if (entry.th32OwnerProcessID != GetCurrentProcessId())
                continue;
            known = 0;
            for (i = 0; i < g_msg_count; i++) {
                if (g_msg_threads[i] == entry.th32ThreadID)
                    known = 1;
            }
            if (known || g_msg_count >= MAX_MSG_HOOKS)
                continue;
            g_msg_hooks[g_msg_count] = SetWindowsHookExW(
                WH_GETMESSAGE, getmsg_hook, g_module, entry.th32ThreadID);
            g_msg_threads[g_msg_count] = entry.th32ThreadID;
            g_msg_count++;
        } while (Thread32Next(snap, &entry));
    }
    CloseHandle(snap);
}

static void refresh_window(void)
{
    HWND previous;
    int best;
    char text[160];
    char class_name[64];
    RECT rect;

    previous = g_hwnd;
    best = 0;
    g_hwnd = NULL;
    EnumWindows(find_window, (LPARAM)&best);
    if (!g_hwnd)
        g_hwnd = previous;
    if (!g_hwnd || g_hwnd == g_logged_hwnd)
        return;
    g_logged_hwnd = g_hwnd;
    SetPropW(g_hwnd, L"MicrosoftTabletPenServiceProperty", (HANDLE)(ULONG_PTR)(
        TABLET_DISABLE_PRESSANDHOLD | TABLET_DISABLE_PENTAPFEEDBACK |
        TABLET_DISABLE_PENBARRELFEEDBACK | TABLET_DISABLE_FLICKS |
        TABLET_DISABLE_FLICKFALLBACKKEYS));
    class_name[0] = 0;
    GetClassNameA(g_hwnd, class_name, 64);
    SetRectEmpty(&rect);
    GetClientRect(g_hwnd, &rect);
    wsprintfA(text, "window hwnd=%p class=%s client=%ld,%ld",
        g_hwnd, class_name, rect.right, rect.bottom);
    log_line(text);
}

static BOOL CALLBACK find_window(HWND hwnd, LPARAM param)
{
    DWORD pid = 0;
    RECT rect;
    int *best_area = (int *)param;
    int area;

    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(hwnd))
        return TRUE;
    if (!GetWindowRect(hwnd, &rect))
        return TRUE;
    area = (rect.right - rect.left) * (rect.bottom - rect.top);
    if (area > *best_area) {
        *best_area = area;
        g_hwnd = hwnd;
    }
    return TRUE;
}

static void emit_points(void)
{
    unsigned char points[MAX_POINTS * POINT_STRIDE];
    Slot copy[MAX_POINTS];
    TouchCb cb;
    void *user;
    int i;
    int count;
    int mouse_down;
    int duplicated;
    DWORD now;

    if (g_stop)
        return;
    cb = g_cb;
    user = (void *)g_user;
    if (!cb || !user || !g_hwnd)
        return;

    EnterCriticalSection(&g_lock);
    CopyMemory(copy, g_slots, sizeof(copy));
    LeaveCriticalSection(&g_lock);

    count = 0;
    for (i = 0; i < MAX_POINTS; i++) {
        if (copy[i].id <= 0 || !copy[i].down)
            continue;
        write_point(points + count * POINT_STRIDE, copy[i].screen);
        count++;
    }

    now = GetTickCount();
    mouse_down = g_have_point && (g_button || (GetAsyncKeyState(VK_LBUTTON) & 0x8000) || now < g_touch_until);
    /* Pointer slots are the fingers. The mouse cursor is the same primary finger.
       Adding it again once the coordinates drift makes count 2, and a hold misses. */
    duplicated = count > 0;
    if (mouse_down && !duplicated) {
        write_point(points + count * POINT_STRIDE, g_point);
        count++;
    }
    if (count == 0 && g_last_count == 0)
        return;
    cb(points, count, user);
    g_last_count = count;
    if (count > 0 && !g_logged_point) {
        char text[96];

        g_logged_point = 1;
        wsprintfA(text, "first point x=%u y=%u count=%d",
            *(unsigned short *)(points + 0x0A),
            *(unsigned short *)(points + 0x0C),
            count);
        log_line(text);
    } else if (count >= 2 && g_logged_point == 1) {
        char text[64];

        g_logged_point = 2;
        wsprintfA(text, "multi count=%d", count);
        log_line(text);
    }
}

static DWORD WINAPI pump_thread(LPVOID unused)
{
    DWORD now;

    (void)unused;
    now = 0;
    timeBeginPeriod(1);
    while (!g_stop) {
        MSG msg;

        if (!g_ll_hook) {
            char text[64];

            g_ll_hook = SetWindowsHookExW(WH_MOUSE_LL, ll_mouse, g_module, 0);
            wsprintfA(text, "ll hook=%p err=%lu", g_ll_hook, GetLastError());
            log_line(text);
        }
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        if (g_ll_log_ready) {
            g_ll_log_ready = 0;
            log_line(g_ll_log);
        }
        now = GetTickCount();
        if (g_registered && !g_prev_proc && now - g_scan_tick > 500) {
            g_scan_tick = now;
            refresh_window();
            hook_process_threads();
            emit_points();
        }
        emit_points();
        Sleep(4);
    }
    timeEndPeriod(1);
    return 0;
}

static void start_thread(void)
{
    if (g_thread)
        return;
    g_stop = 0;
    g_thread = CreateThread(NULL, 0, pump_thread, NULL, 0, NULL);
}

__declspec(dllexport) int __cdecl CVTIsReg(void *reg)
{
    (void)reg;
    return g_registered ? 1 : 0;
}

__declspec(dllexport) int __cdecl CVTRegister(void *reg)
{
    char text[128];

    if (!reg)
        return 0;
    g_cb = *(TouchCb *)((unsigned char *)reg + 0x10);
    g_user = *(void **)((unsigned char *)reg + 0x1C);
    g_registered = 1;
    g_last_count = 0;
    start_thread();
    wsprintfA(text, "CVTRegister cb=%p user=%p", g_cb, g_user);
    log_line(text);
    return 1;
}

__declspec(dllexport) int __cdecl CVTUnRegister(void *reg)
{
    (void)reg;
    g_registered = 0;
    g_cb = NULL;
    g_stop = 1;
    if (g_thread) {
        if (WaitForSingleObject(g_thread, 2000) != WAIT_OBJECT_0)
            return 0;
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    if (g_prev_proc && g_hwnd) {
        UnregisterPointerInputTarget(g_hwnd, PT_TOUCH);
        SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)g_prev_proc);
        g_prev_proc = NULL;
    }
    if (g_ll_hook) {
        UnhookWindowsHookEx(g_ll_hook);
        g_ll_hook = NULL;
    }
    while (g_msg_count > 0) {
        g_msg_count--;
        if (g_msg_hooks[g_msg_count])
            UnhookWindowsHookEx(g_msg_hooks[g_msg_count]);
        g_msg_hooks[g_msg_count] = NULL;
    }
    log_line("CVTUnRegister");
    return 1;
}

__declspec(dllexport) int __cdecl CVTGetDeviceCount(void)
{
    return 1;
}

__declspec(dllexport) int __cdecl CVTGetDevDetail(void *buffer, int count)
{
    (void)buffer;
    (void)count;
    return 1;
}

__declspec(dllexport) int __cdecl CVTStartDevice(void *reg, void *device)
{
    (void)reg;
    (void)device;
    return 1;
}

__declspec(dllexport) int __cdecl CVTEnableTUIO(void *device)
{
    (void)device;
    return 1;
}

#define STUB(name) int __cdecl name(void) { return 0; }

STUB(CVTFindDevice)
STUB(CVTStopDevice)
STUB(CVTGetDeviceData)
STUB(CVTGetDeviceInfo)
STUB(CVTSendCmdDevice)
STUB(CVTGetModulePathName)
STUB(CVTOIGetDeviceStatus)
STUB(CVTOISetDeviceStatus)
STUB(CVTEnableNoCalibrationCoordinate)
STUB(CVTDisableNoCalibrationCoordinate)
STUB(CVTGetCalibrationMode)
STUB(CVTDistinguishCalibrationMode)
STUB(CVTSetCalibrationMode)
STUB(InquireCalibrationMode)
STUB(CVTResetCalibrationFromNVRam)
STUB(CVTOIResetCalibration0FromNVRam)
STUB(CVTOIResetCalibration1FromNVRam)
STUB(CVTResetCalibrationFromCode)
STUB(CVTOIResetCalibration0FromCode)
STUB(CVTOIResetCalibration1FromCode)
STUB(CVTSaveCalibrationData)
STUB(CVTOISaveCalibration0Data)
STUB(CVTOISaveCalibration1Data)
STUB(CVTSetCalibrationData)
STUB(CVTOISetCalibrationData0)
STUB(CVTOISetCalibrationData1)
STUB(CVTOISetRange)
STUB(CVTGetNoCalibrationCoord)
STUB(CVTOIGetNoCalibrationCoord)
STUB(CVTGetCalibrationData)
STUB(CVTOIGetCalibrationData0)
STUB(CVTOIGetRange)
STUB(CVTOIGetCalibrationData1)
STUB(CVTDisableTUIO)
STUB(SetCommand)
STUB(SetFeatureReport_Control)
STUB(GetFeatureReport_Control)
STUB(GetFeatureVersion)
STUB(GetInputReportBufferLength)
STUB(GetInputReport_Interrupt)
STUB(TestGetTotal)
STUB(TestGetBuf)
STUB(GetXTotal)
STUB(GetYTotal)
STUB(SetProperty)
STUB(SetAllEnable)
STUB(SetSignalInit)
STUB(EnableTouch)
STUB(DisableTouch)
STUB(SetTouchMode)
STUB(SetMouseMode)
STUB(SetSingleTouchMode)
STUB(SetMultiTouchMode)
STUB(GetSetingParam)
STUB(GetRbStatus)
STUB(EnableRightButton)
STUB(DisableRightButton)
STUB(GetRbTime)
STUB(SetRbTime)
STUB(GetRbRange)
STUB(SetRbRange)
STUB(GetWheelStatus)
STUB(EnableWheel)
STUB(DisableWheel)
STUB(GetUniqueID)
STUB(GetKey)
STUB(SetKey)
STUB(ReloadKey)
STUB(SaveKey)
STUB(GetMaxPointNum)
STUB(StartTouch)
STUB(InitTouch)
STUB(ExitTouch)

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = instance;
        InitializeCriticalSection(&g_lock);
        DisableThreadLibraryCalls(instance);
    } else if (reason == DLL_PROCESS_DETACH) {
        DeleteCriticalSection(&g_lock);
    }
    return TRUE;
}
