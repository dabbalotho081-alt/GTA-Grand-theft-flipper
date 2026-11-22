// Windows: a window that scales the 480x270 picture up, waveOut sound, keyboard and Xbox
// controller input, and a save file in %APPDATA%\GTF.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include "../src/game.h"

// --- Saving ------------------------------------------------------------------------------------------------

static char save_path[MAX_PATH];

static void find_save_path(void) {
    char dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("APPDATA", dir, sizeof(dir));
    if(n == 0 || n > MAX_PATH - 20) {
        lstrcpyA(save_path, "gtf_save.dat");
        return;
    }
    lstrcatA(dir, "\\GTF");
    CreateDirectoryA(dir, NULL);
    lstrcpyA(save_path, dir);
    lstrcatA(save_path, "\\save.dat");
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
static uint32_t bgra[SH][SW];
static BITMAPINFO bmi;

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

static void present(HWND w) {
    const uint32_t* src = game_pixels();
    for(int i = 0; i < SW * SH; i++) {
        uint32_t c = src[i];
        (&bgra[0][0])[i] = ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
    }
    RECT r;
    GetClientRect(w, &r);
    int cw = r.right, ch = r.bottom;
    // The biggest 16:9 picture that fits, black bars around it.
    int dw = cw, dh = cw * SH / SW;
    if(dh > ch) {
        dh = ch;
        dw = ch * SW / SH;
    }
    int dx = (cw - dw) / 2, dy = (ch - dh) / 2;
    HDC dc = GetDC(w);
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, dx, dy, dw, dh, 0, 0, SW, SH, bgra, &bmi, DIB_RGB_COLORS, SRCCOPY);
    HBRUSH black = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RECT bars[4] = {{0, 0, cw, dy}, {0, dy + dh, cw, ch}, {0, dy, dx, dy + dh}, {dx + dw, dy, cw, dy + dh}};
    for(int i = 0; i < 4; i++) FillRect(dc, &bars[i], black);
    ReleaseDC(w, dc);
}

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
        keys |= key_bit(wp);
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        keys &= ~key_bit(wp);
        return 0;
    case WM_KILLFOCUS:
        keys = 0;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(w, &ps);
        EndPaint(w, &ps);
        present(w);
        return 0;
    }
    }
    return DefWindowProcA(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    find_save_path();
    timeBeginPeriod(1);

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1));
    wc.lpszClassName = "GTFWindow";
    RegisterClassA(&wc);

    // Three times the game's size, or as big as fits the screen.
    int scale = 3;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    while(scale > 1 && (SW * scale > sw - 40 || SH * scale > sh - 80)) scale--;
    RECT r = {0, 0, SW * scale, SH * scale};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    HWND w = CreateWindowA("GTFWindow", "GTF - Grand Theft Flipper: Berlin", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT,
                           CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(w, show);

    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = SW;
    bmi.bmiHeader.biHeight = -SH; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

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
        uint32_t k = GetForegroundWindow() == w ? keys | pad_keys() : 0;
        game_frame((float)dt, k);
        sound_pump();
        present(w);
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
