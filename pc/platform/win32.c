// Windows: an OpenGL 3.3 window, waveOut sound, keyboard, mouse and Xbox controller input, and
// a save file in %APPDATA%\GTF.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include "../src/game.h"
#include "gl.h"

// --- Saving ------------------------------------------------------------------------------------------------

static char save_path[MAX_PATH], log_path[MAX_PATH];

static void find_save_path(void) {
    char dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("APPDATA", dir, sizeof(dir));
    if(n == 0 || n > MAX_PATH - 20) {
        lstrcpyA(save_path, "gtf_save.dat");
        lstrcpyA(log_path, "gtf_log.txt");
        return;
    }
    lstrcatA(dir, "\\GTF");
    CreateDirectoryA(dir, NULL);
    lstrcpyA(save_path, dir);
    lstrcatA(save_path, "\\save.dat");
    lstrcpyA(log_path, dir);
    lstrcatA(log_path, "\\log.txt");
}

void plat_save(const void* data, int size) {
    HANDLE f = CreateFileA(save_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if(f == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(f, data, (DWORD)size, &w, NULL);
    CloseHandle(f);
}

int plat_load(void* data, int size) {
    HANDLE f = CreateFileA(save_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if(f == INVALID_HANDLE_VALUE) return 0;
    DWORD r = 0;
    ReadFile(f, data, (DWORD)size, &r, NULL);
    CloseHandle(f);
    return (int)r;
}

// --- Sound ------------------------------------------------------------------------------------------------------

#define RATE 44100
#define CHUNK 1024
#define CHUNKS 4
static HWAVEOUT wave;
static WAVEHDR hdr[CHUNKS];
static int16_t pcm[CHUNKS][CHUNK];

static void sound_open(void) {
    WAVEFORMATEX f = {0};
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 1;
    f.nSamplesPerSec = RATE;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 2;
    f.nAvgBytesPerSec = RATE * 2;
    if(waveOutOpen(&wave, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        wave = NULL;
        return;
    }
    for(int i = 0; i < CHUNKS; i++) {
        hdr[i].lpData = (LPSTR)pcm[i];
        hdr[i].dwBufferLength = sizeof(pcm[i]);
        waveOutPrepareHeader(wave, &hdr[i], sizeof(WAVEHDR));
        hdr[i].dwFlags |= WHDR_DONE;
    }
}

static void sound_pump(void) {
    if(!wave) return;
    for(int i = 0; i < CHUNKS; i++) {
        if(!(hdr[i].dwFlags & WHDR_DONE)) continue;
        game_audio(pcm[i], CHUNK, RATE);
        hdr[i].dwFlags &= ~WHDR_DONE;
        waveOutWrite(wave, &hdr[i], sizeof(WAVEHDR));
    }
}

// --- Controller (XInput, loaded if the DLL is there) ---------------------------------------------------------

typedef struct {
    WORD buttons;
    BYTE lt, rt;
    SHORT lx, ly, rx, ry;
} PadState;
typedef struct {
    DWORD packet;
    PadState pad;
} XState;
typedef DWORD(WINAPI* XInputGetStateFn)(DWORD, XState*);
static XInputGetStateFn xinput_get;

static void pad_open(void) {
    const char* dlls[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
    for(int i = 0; i < 3 && !xinput_get; i++) {
        HMODULE m = LoadLibraryA(dlls[i]);
        if(m) xinput_get = (XInputGetStateFn)(void*)GetProcAddress(m, "XInputGetState");
    }
}

static uint32_t pad_keys(void) {
    if(!xinput_get) return 0;
    XState s;
    if(xinput_get(0, &s) != 0) return 0;
    uint32_t k = 0;
    WORD b = s.pad.buttons;
    const int dead = 12000;
    if((b & 0x0001) || s.pad.ly > dead) k |= KEY_UP;
    if((b & 0x0002) || s.pad.ly < -dead) k |= KEY_DOWN;
    if((b & 0x0004) || s.pad.lx < -dead) k |= KEY_LEFT;
    if((b & 0x0008) || s.pad.lx > dead) k |= KEY_RIGHT;
    if(b & 0x0010) k |= KEY_BACK; // Start
    if(b & 0x0020) k |= KEY_MAP; // Back
    if(b & 0x1000) k |= KEY_FIRE; // A
    if(b & 0x4000) k |= KEY_ENTER; // X
    if(b & 0x2000) k |= KEY_BRAKE; // B
    if(b & 0x8000) k |= KEY_WEAPON; // Y
    if(b & 0x0200) k |= KEY_RADIO; // RB
    if(s.pad.rt > 60) k |= KEY_UP; // triggers drive too
    if(s.pad.lt > 60) k |= KEY_DOWN;
    return k;
}

// --- Window --------------------------------------------------------------------------------------------------

static uint32_t keys;
static bool fullscreen;
static WINDOWPLACEMENT saved_place = {sizeof(WINDOWPLACEMENT)};

static uint32_t key_bit(WPARAM vk) {
    switch(vk) {
    case VK_UP:
    case 'W':
        return KEY_UP;
    case VK_DOWN:
    case 'S':
        return KEY_DOWN;
    case VK_LEFT:
    case 'A':
        return KEY_LEFT;
    case VK_RIGHT:
    case 'D':
        return KEY_RIGHT;
    case VK_SPACE:
    case VK_CONTROL:
        return KEY_FIRE;
    case VK_RETURN:
    case 'E':
    case 'F':
        return KEY_ENTER;
    case VK_ESCAPE:
    case 'P':
        return KEY_BACK;
    case 'Q':
    case VK_TAB:
        return KEY_WEAPON;
    case 'R':
        return KEY_RADIO;
    case 'M':
        return KEY_MAP;
    case VK_SHIFT:
        return KEY_BRAKE;
    }
    return 0;
}

static void toggle_fullscreen(HWND w) {
    DWORD style = GetWindowLongA(w, GWL_STYLE);
    if(!fullscreen) {
        MONITORINFO mi = {sizeof(mi)};
        if(GetWindowPlacement(w, &saved_place) && GetMonitorInfoA(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongA(w, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(w, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            fullscreen = true;
        }
    } else {
        SetWindowLongA(w, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(w, &saved_place);
        SetWindowPos(w, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        fullscreen = false;
    }
}

// --- OpenGL ---------------------------------------------------------------------------------------------

static HDC dc;
static HMODULE opengl32;
static bool captured; // the mouse steers: hidden and held in the window

static void log_line(const char* msg) {
    HANDLE f = CreateFileA(log_path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if(f == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(f, msg, (DWORD)lstrlenA(msg), &w, NULL);
    WriteFile(f, "\r\n", 2, &w, NULL);
    CloseHandle(f);
}

static void* gl_proc(const char* name) {
    void* p = (void*)wglGetProcAddress(name);
    if(p == NULL || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1) {
        p = (void*)GetProcAddress(opengl32, name);
    }
    return p;
}

#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x0001
typedef HGLRC(WINAPI* CreateContextAttribsFn)(HDC, HGLRC, const int*);
typedef BOOL(WINAPI* SwapIntervalFn)(int);

static bool gl_start(HWND w) {
    dc = GetDC(w);
    PIXELFORMATDESCRIPTOR pfd = {0};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    int pf = ChoosePixelFormat(dc, &pfd);
    if(!pf || !SetPixelFormat(dc, pf, &pfd)) return false;
    HGLRC legacy = wglCreateContext(dc);
    if(!legacy || !wglMakeCurrent(dc, legacy)) return false;
    opengl32 = LoadLibraryA("opengl32.dll");
    CreateContextAttribsFn create = (CreateContextAttribsFn)(void*)wglGetProcAddress("wglCreateContextAttribsARB");
    if(create) {
        const int attrs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 3, WGL_CONTEXT_MINOR_VERSION_ARB, 3, WGL_CONTEXT_PROFILE_MASK_ARB,
                             WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
        HGLRC core = create(dc, NULL, attrs);
        if(core) {
            wglMakeCurrent(dc, core);
            wglDeleteContext(legacy);
        }
    }
    SwapIntervalFn swap = (SwapIntervalFn)(void*)wglGetProcAddress("wglSwapIntervalEXT");
    if(swap) swap(1);
    const char* (WINAPI * get_string)(unsigned) = (const char*(WINAPI*)(unsigned))gl_proc("glGetString");
    if(get_string) {
        const char* v = get_string(0x1F02); // GL_VERSION
        const char* r = get_string(0x1F01); // GL_RENDERER
        if(v) log_line(v);
        if(r) log_line(r);
    }
    return gl_load(gl_proc, log_line);
}

static void capture_mouse(HWND w, bool on) {
    if(on == captured) return;
    captured = on;
    if(on) {
        RECT r;
        GetClientRect(w, &r);
        MapWindowPoints(w, NULL, (POINT*)&r, 2);
        ClipCursor(&r);
        while(ShowCursor(FALSE) >= 0) {
        }
    } else {
        ClipCursor(NULL);
        while(ShowCursor(TRUE) < 0) {
        }
    }
}

static uint32_t mouse_keys;

static LRESULT CALLBACK wndproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch(msg) {
    case WM_CLOSE:
        save_game();
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_SYSKEYDOWN:
        if(wp == VK_RETURN && (lp & (1 << 29))) {
            toggle_fullscreen(w);
            return 0;
        }
        if(wp == VK_F4) break;
        keys |= key_bit(wp);
        return 0;
    case WM_KEYDOWN:
        if(wp == VK_F11) {
            toggle_fullscreen(w);
            return 0;
        }
        if(wp == VK_ESCAPE) capture_mouse(w, false);
        keys |= key_bit(wp);
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        keys &= ~key_bit(wp);
        return 0;
    case WM_KILLFOCUS:
        keys = 0;
        mouse_keys = 0;
        capture_mouse(w, false);
        return 0;
    case WM_SIZE:
        gl_resize(LOWORD(lp), HIWORD(lp));
        if(captured) {
            capture_mouse(w, false);
            capture_mouse(w, true);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if(!captured) capture_mouse(w, true);
        else mouse_keys |= KEY_FIRE;
        return 0;
    case WM_LBUTTONUP:
        mouse_keys &= ~KEY_FIRE;
        return 0;
    case WM_RBUTTONDOWN:
        if(captured) mouse_keys |= KEY_BRAKE;
        return 0;
    case WM_RBUTTONUP:
        mouse_keys &= ~KEY_BRAKE;
        return 0;
    case WM_INPUT: {
        RAWINPUT raw;
        UINT size = sizeof(raw);
        if(GetRawInputData((HRAWINPUT)lp, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
           raw.header.dwType == RIM_TYPEMOUSE && captured) {
            game_mouse((float)raw.data.mouse.lLastX);
        }
        break;
    }
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcA(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    find_save_path();
    timeBeginPeriod(1);

    WNDCLASSA wc = {0};
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1));
    wc.lpszClassName = "GTFWindow";
    RegisterClassA(&wc);

    // 1280 x 720, or smaller to fit the screen.
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int ww = 1280, wh = 720;
    if(ww > sw - 40) {
        ww = sw - 40;
        wh = ww * 9 / 16;
    }
    if(wh > sh - 80) {
        wh = sh - 80;
        ww = wh * 16 / 9;
    }
    RECT r = {0, 0, ww, wh};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    HWND w = CreateWindowA("GTFWindow", "GTF - Grand Theft Flipper: Berlin", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT,
                           CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(w, show);

    RECT cr;
    GetClientRect(w, &cr);
    if(!gl_start(w)) {
        MessageBoxA(w, "GTF needs graphics drivers with OpenGL 3.3.\n\nPlease update your graphics drivers, or play the browser version (gtf.html).",
                    "GTF", MB_ICONERROR);
        return 1;
    }
    gl_resize(cr.right, cr.bottom);
    RAWINPUTDEVICE rid = {0x01, 0x02, 0, w}; // the mouse
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    LARGE_INTEGER freq, last, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    game_init((uint32_t)last.QuadPart ^ GetTickCount());
    sound_open();
    pad_open();

    const double frame = 1.0 / 60;
    for(;;) {
        MSG m;
        while(PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if(m.message == WM_QUIT) goto done;
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        QueryPerformanceCounter(&now);
        double dt = (double)(now.QuadPart - last.QuadPart) / freq.QuadPart;
        if(dt < frame) {
            DWORD ms = (DWORD)((frame - dt) * 1000);
            Sleep(ms > 1 ? ms - 1 : 0);
            sound_pump();
            continue;
        }
        last = now;
        uint32_t k = GetForegroundWindow() == w ? keys | mouse_keys | pad_keys() : 0;
        game_frame((float)dt, k);
        sound_pump();
        SwapBuffers(dc);
        if(game_wants_quit() && IsWindow(w)) DestroyWindow(w);
    }
done:
    if(wave) {
        waveOutReset(wave);
        for(int i = 0; i < CHUNKS; i++) waveOutUnprepareHeader(wave, &hdr[i], sizeof(WAVEHDR));
        waveOutClose(wave);
    }
    timeEndPeriod(1);
    return 0;
}
