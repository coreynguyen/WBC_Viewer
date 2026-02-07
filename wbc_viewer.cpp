/*
 * WBC Archive Viewer / Manager (Fixed & Verified)
 * Win32 + GDI, Windows XP compatible
 * Compile: MinGW (pre-C++11), UNICODE
 * Link: -lgdi32 -lole32 -loleaut32 -lcomctl32 -lcomdlg32 -lshlwapi -luuid -mwindows
 */
#define IDI_APPICON 1
#define WINVER         0x0501
#define _WIN32_WINNT   0x0501
#define _WIN32_IE      0x0501
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <olectl.h>
#include <ole2.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <wctype.h>

/* ═══════════════════════════════════════════════════════════════════════════
   WBC Format Constants
   ═══════════════════════════════════════════════════════════════════════════ */

#define WBC_MAGIC           0x95FA16ABu
#define WBC_DESC_MAGIC      0xF071CDE2u
#define WBC_HEADER_SIZE     0x21A0
#define WBC_IMAGE_TABLE_OFF 0x894
#define WBC_TABLE_ENTRY_OFF 0x898
#define WBC_TABLE_ENTRY_SZ  40
#define WBC_DESC_SIZE       0x828
#define WBC_MAX_IMAGES      160

/* Descriptor field offsets */
#define WDESC_MAGIC         0x000
#define WDESC_FILENAME      0x00C
#define WDESC_TITLE         0x10C
#define WDESC_CREDIT        0x20C
#define WDESC_DESCRIPTION   0x30C
#define WDESC_EXTENSION     0x38C
#define WDESC_JPEG_SZ       0x394
#define WDESC_BMP_SZ        0x398
#define WDESC_TIMESTAMP     0x42C

/* ═══════════════════════════════════════════════════════════════════════════
   Data Structures
   ═══════════════════════════════════════════════════════════════════════════ */

struct WbcImageEntry {
    DWORD   blockOffset;
    DWORD   blockSize;
    DWORD   jpegSize;
    DWORD   bmpSize;
    DWORD   timestamp;
    char    filename[256];
    char    title[256];
    char    credit[256];
    char    description[128];
    char    extension[8];
    HBITMAP hThumb;
    int     thumbW, thumbH;
    HBITMAP hFull;
    int     fullW, fullH;
};

struct WbcArchive {
    WCHAR           path[MAX_PATH];
    char            collTitle[256];
    DWORD           version;
    int             count;
    WbcImageEntry   images[WBC_MAX_IMAGES];
    HANDLE          hFile;
    HANDLE          hMap;
    BYTE* pData;
    DWORD           fileSize;
};

/* ═══════════════════════════════════════════════════════════════════════════
   Globals
   ═══════════════════════════════════════════════════════════════════════════ */

static const WCHAR* g_szAppName  = L"WBC Archive Viewer";
static const WCHAR* g_szClass    = L"WbcViewerClass";

static HINSTANCE g_hInst;
static HWND      g_hWnd;
static HWND      g_hList;
static HWND      g_hStatus;
static HWND      g_hMenuBar = NULL; /* Custom menu bar window */

static WbcArchive g_arc;
static int        g_selIdx = -1;

#define THUMB_STRIP_W   180
#define THUMB_ITEM_H    100
#define TOOLBAR_H       32
#define STATUS_H        22
#define MENUBAR_H       26

/* Command IDs */
#define IDM_OPEN           1001
#define IDM_EXPORT_ONE     1002
#define IDM_EXPORT_ALL     1003
#define IDM_CLOSE          1004
#define IDM_EXIT           1005
#define IDM_ABOUT          1006
#define IDM_DEFRAG         1007
#define IDM_FIT_WINDOW     1008
#define IDM_ACTUAL_SIZE    1009
#define IDM_NEXT           1010
#define IDM_PREV           1011
#define IDM_ZOOM_IN        1015
#define IDM_ZOOM_OUT       1016
#define IDM_ZOOM_RESET     1017
#define IDM_THEME_DARK     1012
#define IDM_THEME_LIGHT    1013
#define IDM_THEME_AUTO     1014

#define IDC_THUMBLIST       2001
#define IDC_MENUBAR         5001

/* Toolbar button IDs */
#define TB_OPEN             3001
#define TB_EXPORT_ONE       3002
#define TB_EXPORT_ALL       3003
#define TB_PREV             3004
#define TB_NEXT             3005

/* View State */
static BOOL   g_fitWindow = TRUE;
static double g_zoom = 1.0;
static int    g_scrollX = 0, g_scrollY = 0;
static BOOL   g_dragging = FALSE;
static POINT  g_dragStart;
static int    g_dragScrollX, g_dragScrollY;

#define ZOOM_MIN    0.05
#define ZOOM_MAX    16.0
#define ZOOM_STEP   1.2

static void ClampZoom(void) {
    if (g_zoom < ZOOM_MIN) g_zoom = ZOOM_MIN;
    if (g_zoom > ZOOM_MAX) g_zoom = ZOOM_MAX;
}

static void ZoomToFit(void) { g_fitWindow = TRUE; g_scrollX = g_scrollY = 0; }
static void ZoomActualSize(void) { g_fitWindow = FALSE; g_zoom = 1.0; g_scrollX = g_scrollY = 0; }

static void ZoomAroundPoint(double newZoom, int viewX, int viewY, int areaW, int areaH) {
    if (g_selIdx < 0 || !g_arc.images[g_selIdx].hFull) return;
    WbcImageEntry* e = &g_arc.images[g_selIdx];
    double oldZoom = g_zoom;
    g_zoom = newZoom; ClampZoom(); g_fitWindow = FALSE;

    double oldDispW = e->fullW * oldZoom, oldDispH = e->fullH * oldZoom;
    double newDispW = e->fullW * g_zoom, newDispH = e->fullH * g_zoom;
    double imgCx = (areaW - oldDispW) / 2.0 - g_scrollX;
    double imgCy = (areaH - oldDispH) / 2.0 - g_scrollY;
    double ix = (viewX - imgCx) / oldZoom;
    double iy = (viewY - imgCy) / oldZoom;
    double newImgCx = viewX - ix * g_zoom;
    double newImgCy = viewY - iy * g_zoom;

    g_scrollX = (int)((areaW - newDispW) / 2.0 - newImgCx);
    g_scrollY = (int)((areaH - newDispH) / 2.0 - newImgCy);
}

/* ═══════════════════════════════════════════════════════════════════════════
   Theme Support
   ═══════════════════════════════════════════════════════════════════════════ */

struct AppTheme {
    COLORREF bg, stripBg, stripSel, text, textDim, border;
    COLORREF toolbarBg, statusBg, statusText, tbHov, tbPress;
    COLORREF checkerA, checkerB, thumbBorder;
    BOOL isDark;
};

static const AppTheme DARK_THEME = {
    RGB(30,30,30),   RGB(38,38,42),   RGB(55,90,140),
    RGB(210,210,210), RGB(140,140,140), RGB(55,55,60),
    RGB(45,45,50),   RGB(35,35,40),   RGB(180,180,180),
    RGB(65,65,72),   RGB(50,80,130),
    RGB(42,42,46),   RGB(50,50,54),   RGB(60,60,65),
    TRUE
};

static const AppTheme LIGHT_THEME = {
    RGB(240,240,240), RGB(248,248,248), RGB(200,220,245),
    RGB(30,30,30),    RGB(100,100,100), RGB(210,210,215),
    RGB(245,245,248), RGB(238,238,242), RGB(60,60,60),
    RGB(218,222,230), RGB(190,210,240),
    RGB(225,225,228), RGB(235,235,238), RGB(190,190,195),
    FALSE
};

static AppTheme T;
static HBRUSH g_hBrStripBg = NULL;
static HBRUSH g_hBrStatusBg = NULL;
static int g_themeMode = 0; /* 0=auto, 1=dark, 2=light */

/* Uxtheme / Dark Mode APIs */
typedef HRESULT (WINAPI *pfnDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
typedef BOOL (WINAPI *PFN_AllowDarkModeForWindow)(HWND, BOOL);
typedef BOOL (WINAPI *PFN_SetPreferredAppMode)(int);
typedef void (WINAPI *PFN_FlushMenuThemes)(void);
typedef HRESULT (WINAPI *PFN_SetWindowTheme)(HWND, LPCWSTR, LPCWSTR);

static pfnDwmSetWindowAttribute pDwmSetAttr = NULL;
static PFN_AllowDarkModeForWindow pAllowDarkModeForWindow = NULL;
static PFN_SetPreferredAppMode pSetPreferredAppMode = NULL;
static PFN_FlushMenuThemes pFlushMenuThemes = NULL;
static PFN_SetWindowTheme pSetWindowTheme = NULL;

static void LoadThemeApis(void) {
    HMODULE hDwm = LoadLibraryW(L"dwmapi.dll");
    if (hDwm) pDwmSetAttr = (pfnDwmSetWindowAttribute)GetProcAddress(hDwm, "DwmSetWindowAttribute");

    HMODULE hUx = LoadLibraryW(L"uxtheme.dll");
    if (hUx) {
        pSetWindowTheme = (PFN_SetWindowTheme)GetProcAddress(hUx, "SetWindowTheme");
        /* Ordinal 132: AllowDarkModeForWindow */
        pAllowDarkModeForWindow = (PFN_AllowDarkModeForWindow)GetProcAddress(hUx, MAKEINTRESOURCEA(132));
        /* Ordinal 135: SetPreferredAppMode (1903+) or AllowDarkModeForApp (1809) */
        pSetPreferredAppMode = (PFN_SetPreferredAppMode)GetProcAddress(hUx, MAKEINTRESOURCEA(135));
        /* Ordinal 136: FlushMenuThemes */
        pFlushMenuThemes = (PFN_FlushMenuThemes)GetProcAddress(hUx, MAKEINTRESOURCEA(136));
    }
}

static BOOL DetectSystemDarkMode(void) {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD val = 1, sz = sizeof(val);
        RegQueryValueExW(hKey, L"AppsUseLightTheme", NULL, NULL, (BYTE*)&val, &sz);
        RegCloseKey(hKey);
        return (val == 0);
    }
    return FALSE;
}

static void RecreateThemeBrushes(void) {
    if (g_hBrStripBg)  DeleteObject(g_hBrStripBg);
    if (g_hBrStatusBg) DeleteObject(g_hBrStatusBg);
    g_hBrStripBg  = CreateSolidBrush(T.stripBg);
    g_hBrStatusBg = CreateSolidBrush(T.statusBg);
}

static HMENU CreateAppMenu(void); /* forward */

static void ApplyTheme(BOOL dark) {
    T = dark ? DARK_THEME : LIGHT_THEME;
    RecreateThemeBrushes();

    /* 1. Force global app mode preference (Critical for Menus) */
    if (pSetPreferredAppMode) pSetPreferredAppMode(dark ? 2 : 0);

    /* 2. Flush menu themes immediately */
    if (pFlushMenuThemes) pFlushMenuThemes();

    if (g_hWnd) {
        /* 3. Apply to Main Window Frame */
        if (pDwmSetAttr) {
            BOOL v = dark;
            if (FAILED(pDwmSetAttr(g_hWnd, 20, &v, sizeof(v))))
                pDwmSetAttr(g_hWnd, 19, &v, sizeof(v));
        }

        /* 4. Apply to ListBox Scrollbars explicitly */
        if (pSetWindowTheme && g_hList) {
            pSetWindowTheme(g_hList, dark ? L"DarkMode_Explorer" : NULL, NULL);
        }

        /* 5. Recreate menus */
        CreateAppMenu();

        /* 6. FORCE REDRAWS */

        /* Redraw Main Window */
        SetWindowPos(g_hWnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        InvalidateRect(g_hWnd, NULL, TRUE);

        /* Redraw ListBox */
        if (g_hList) {
            InvalidateRect(g_hList, NULL, TRUE);
            UpdateWindow(g_hList); /* Force immediate paint */
        }

        /* Redraw Menu Bar */
        if (g_hMenuBar) {
            InvalidateRect(g_hMenuBar, NULL, TRUE);
            UpdateWindow(g_hMenuBar);
        }

        /* ---> FIX: Explicitly redraw the Status Bar <--- */
        if (g_hStatus) {
            InvalidateRect(g_hStatus, NULL, TRUE);
            UpdateWindow(g_hStatus); /* Force immediate paint */
        }
    }
}

static void SetThemeMode(int mode) {
    g_themeMode = mode;
    BOOL dark;
    if (mode == 1) dark = TRUE;
    else if (mode == 2) dark = FALSE;
    else dark = DetectSystemDarkMode();
    ApplyTheme(dark);
}

/* ═══════════════════════════════════════════════════════════════════════════
   Forward Declarations
   ═══════════════════════════════════════════════════════════════════════════ */

static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
static void     Arc_Close(void);
static BOOL     Arc_Open(const WCHAR* path);
static HBITMAP  DecodeJpegFromMemory(const BYTE* data, DWORD size, int* outW, int* outH);
static HBITMAP  DecodeBmpFromMemory(const BYTE* data, DWORD size, int* outW, int* outH);
static void     PaintViewer(HDC hdc, const RECT* rc);
static void     PaintThumbItem(DRAWITEMSTRUCT* dis);
static void     UpdateStatusBar(void);
static void     SelectImage(int idx);
static void     ExportImage(int idx);
static void     ExportAllImages(void);
static void     DoOpenFile(void);
static void     DoDefrag(void);
static void     NavigateImage(int delta);

/* ═══════════════════════════════════════════════════════════════════════════
   Helpers
   ═══════════════════════════════════════════════════════════════════════════ */

static void NarrowToWide(WCHAR* dst, const char* src, int maxLen) {
    MultiByteToWideChar(CP_ACP, 0, src, -1, dst, maxLen);
}

static void FormatSize(WCHAR* buf, int bufLen, DWORD bytes) {
    if (bytes >= 1048576) _snwprintf(buf, bufLen, L"%.1f MB", (double)bytes / 1048576.0);
    else if (bytes >= 1024) _snwprintf(buf, bufLen, L"%.1f KB", (double)bytes / 1024.0);
    else _snwprintf(buf, bufLen, L"%u bytes", bytes);
}

static void FormatTimestamp(WCHAR* buf, int bufLen, DWORD ts) {
    if (ts == 0) { lstrcpyW(buf, L"N/A"); return; }
    time_t t = (time_t)ts;
    struct tm* lt = localtime(&t);
    if (lt) _snwprintf(buf, bufLen, L"%04d-%02d-%02d %02d:%02d", lt->tm_year+1900, lt->tm_mon+1, lt->tm_mday, lt->tm_hour, lt->tm_min);
    else lstrcpyW(buf, L"Invalid");
}

/* ═══════════════════════════════════════════════════════════════════════════
   Image Decoding
   ═══════════════════════════════════════════════════════════════════════════ */

static HBITMAP DecodeJpegFromMemory(const BYTE* data, DWORD size, int* outW, int* outH) {
    HBITMAP hBmp = NULL;
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!hMem) return NULL;
    void* pMem = GlobalLock(hMem);
    memcpy(pMem, data, size);
    GlobalUnlock(hMem);
    IStream* pStream = NULL;
    if (SUCCEEDED(CreateStreamOnHGlobal(hMem, TRUE, &pStream))) {
        IPicture* pPic = NULL;
        if (SUCCEEDED(OleLoadPicture(pStream, (LONG)size, FALSE, IID_IPicture, (void**)&pPic))) {
            OLE_XSIZE_HIMETRIC cx; OLE_YSIZE_HIMETRIC cy;
            pPic->get_Width(&cx); pPic->get_Height(&cy);
            HDC hScreen = GetDC(NULL);
            int px = MulDiv(cx, GetDeviceCaps(hScreen, LOGPIXELSX), 2540);
            int py = MulDiv(cy, GetDeviceCaps(hScreen, LOGPIXELSY), 2540);
            ReleaseDC(NULL, hScreen);
            BITMAPINFO bmi; ZeroMemory(&bmi, sizeof(bmi));
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = px; bmi.bmiHeader.biHeight = -py;
            bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32;
            void* pBits; HDC hMemDC = CreateCompatibleDC(NULL);
            hBmp = CreateDIBSection(hMemDC, &bmi, DIB_RGB_COLORS, &pBits, NULL, 0);
            if (hBmp) {
                HGDIOBJ hOld = SelectObject(hMemDC, hBmp);
                RECT rc = {0, 0, px, py};
                pPic->Render(hMemDC, 0, 0, px, py, 0, cy, cx, -cy, &rc);
                SelectObject(hMemDC, hOld);
                *outW = px; *outH = py;
            }
            DeleteDC(hMemDC); pPic->Release();
        }
        pStream->Release();
    } else GlobalFree(hMem);
    return hBmp;
}

static HBITMAP DecodeBmpFromMemory(const BYTE* data, DWORD size, int* outW, int* outH) {
    if (size < 54 || data[0] != 'B' || data[1] != 'M') return NULL;
    const BITMAPFILEHEADER* bf = (const BITMAPFILEHEADER*)data;
    const BITMAPINFOHEADER* bi = (const BITMAPINFOHEADER*)(data + sizeof(BITMAPFILEHEADER));
    const BYTE* bits = data + bf->bfOffBits;
    int w = bi->biWidth, h = bi->biHeight, absH = h < 0 ? -h : h;
    BITMAPINFO bmi; ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w; bmi.bmiHeader.biHeight = -absH;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32;
    void* pBits; HDC hdc = CreateCompatibleDC(NULL);
    HBITMAP hBmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &pBits, NULL, 0);
    if (hBmp) {
        int srcStride = ((w * (bi->biBitCount / 8) + 3) & ~3);
        DWORD* dst = (DWORD*)pBits;
        for (int y = 0; y < absH; y++) {
            int srcY = (h > 0) ? (absH - 1 - y) : y;
            const BYTE* srcRow = bits + srcY * srcStride;
            for (int x = 0; x < w; x++) {
                int idx = x * (bi->biBitCount / 8);
                dst[y * w + x] = (srcRow[idx]) | (srcRow[idx+1] << 8) | (srcRow[idx+2] << 16) | (0xFFu << 24);
            }
        }
        *outW = w; *outH = absH;
    }
    DeleteDC(hdc); return hBmp;
}

/* ═══════════════════════════════════════════════════════════════════════════
   Archive Logic
   ═══════════════════════════════════════════════════════════════════════════ */

static void Arc_Close(void) {
    for (int i = 0; i < g_arc.count; i++) {
        if (g_arc.images[i].hThumb) DeleteObject(g_arc.images[i].hThumb);
        if (g_arc.images[i].hFull)  DeleteObject(g_arc.images[i].hFull);
        g_arc.images[i].hThumb = NULL; g_arc.images[i].hFull = NULL;
    }
    if (g_arc.pData) UnmapViewOfFile(g_arc.pData);
    if (g_arc.hMap) CloseHandle(g_arc.hMap);
    if (g_arc.hFile && g_arc.hFile != INVALID_HANDLE_VALUE) CloseHandle(g_arc.hFile);
    memset(&g_arc, 0, sizeof(g_arc));
    g_selIdx = -1; g_scrollX = g_scrollY = 0;
}

static DWORD RU32(const BYTE* p) { return p[0] | (p[1]<<8) | (p[2]<<16) | (p[3]<<24); }
static void ReadFixedStr(char* dst, const BYTE* src, int maxLen) {
    memcpy(dst, src, maxLen); dst[maxLen - 1] = '\0';
}

static BOOL Arc_Open(const WCHAR* path) {
    Arc_Close();
    g_arc.hFile = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (g_arc.hFile == INVALID_HANDLE_VALUE) return FALSE;
    g_arc.fileSize = GetFileSize(g_arc.hFile, NULL);
    g_arc.hMap = CreateFileMappingW(g_arc.hFile, NULL, PAGE_READONLY, 0, 0, NULL);
    g_arc.pData = (BYTE*)MapViewOfFile(g_arc.hMap, FILE_MAP_READ, 0, 0, 0);
    if (!g_arc.pData || RU32(g_arc.pData) != WBC_MAGIC) { Arc_Close(); return FALSE; }

    lstrcpynW(g_arc.path, path, MAX_PATH);
    const BYTE* d = g_arc.pData;
    ReadFixedStr(g_arc.collTitle, d + 0x0C, 256);
    g_arc.count = (int)RU32(d + WBC_IMAGE_TABLE_OFF);
    if (g_arc.count > WBC_MAX_IMAGES) g_arc.count = WBC_MAX_IMAGES;

    for (int i = 0; i < g_arc.count; i++) {
        WbcImageEntry* e = &g_arc.images[i];
        const BYTE* te = d + WBC_TABLE_ENTRY_OFF + i * WBC_TABLE_ENTRY_SZ;
        e->blockOffset = RU32(te);
        e->blockSize   = RU32(te + 4);
        e->timestamp   = RU32(te + 12);
        const BYTE* desc = d + e->blockOffset;
        ReadFixedStr(e->filename, desc + WDESC_FILENAME, 256);
        ReadFixedStr(e->title, desc + WDESC_TITLE, 256);
        e->jpegSize = RU32(desc + WDESC_JPEG_SZ);
        e->bmpSize  = RU32(desc + WDESC_BMP_SZ);
        DWORD bmpOff = e->blockOffset + WBC_DESC_SIZE + e->jpegSize;
        if (e->bmpSize >= 54 && bmpOff + e->bmpSize <= g_arc.fileSize)
            e->hThumb = DecodeBmpFromMemory(d + bmpOff, e->bmpSize, &e->thumbW, &e->thumbH);
    }
    SendMessageW(g_hList, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < g_arc.count; i++) SendMessageW(g_hList, LB_ADDSTRING, 0, (LPARAM)L"");

    WCHAR title[512], wTitle[256];
    NarrowToWide(wTitle, g_arc.collTitle, 256);
    _snwprintf(title, 512, L"%s - %s [%d images] - %s", PathFindFileNameW(path), wTitle, g_arc.count, g_szAppName);
    SetWindowTextW(g_hWnd, title);

    if (g_arc.count > 0) SelectImage(0);
    UpdateStatusBar();
    return TRUE;
}

static void SelectImage(int idx) {
    if (idx < 0 || idx >= g_arc.count) return;
    g_selIdx = idx; g_scrollX = g_scrollY = 0; g_fitWindow = TRUE; g_zoom = 1.0;
    WbcImageEntry* e = &g_arc.images[idx];
    if (!e->hFull && g_arc.pData) {
        DWORD jpegOff = e->blockOffset + WBC_DESC_SIZE;
        e->hFull = DecodeJpegFromMemory(g_arc.pData + jpegOff, e->jpegSize, &e->fullW, &e->fullH);
    }
    SendMessageW(g_hList, LB_SETCURSEL, idx, 0);
    UpdateStatusBar();
    InvalidateRect(g_hWnd, NULL, FALSE);
}

static void NavigateImage(int delta) {
    if (g_arc.count == 0) return;
    int next = g_selIdx + delta;
    if (next < 0) next = g_arc.count - 1;
    if (next >= g_arc.count) next = 0;
    SelectImage(next);
}

/* ═══════════════════════════════════════════════════════════════════════════
   Export & Defrag & Open
   ═══════════════════════════════════════════════════════════════════════════ */

static BOOL WriteDataToFile(const WCHAR* path, const BYTE* data, DWORD size) {
    HANDLE hf = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (hf == INVALID_HANDLE_VALUE) return FALSE;
    DWORD wr; WriteFile(hf, data, size, &wr, NULL); CloseHandle(hf);
    return (wr == size);
}

static void DoOpenFile(void) {
    WCHAR path[MAX_PATH] = L"";
    OPENFILENAMEW ofn; ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hWnd;
    ofn.lpstrFilter = L"WBC Archives (*.wbc)\0*.wbc\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) Arc_Open(path);
}

static void ExportImage(int idx) {
    if (idx < 0 || !g_arc.pData) return;
    WbcImageEntry* e = &g_arc.images[idx];
    WCHAR path[MAX_PATH]; NarrowToWide(path, e->filename, 256);
    OPENFILENAMEW ofn = { sizeof(ofn), g_hWnd };
    ofn.lpstrFilter = L"JPEG Image (*.jpg)\0*.jpg\0"; ofn.lpstrFile = path; ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (GetSaveFileNameW(&ofn)) WriteDataToFile(path, g_arc.pData + e->blockOffset + WBC_DESC_SIZE, e->jpegSize);
}

static void ExportAllImages(void) {
    if (!g_arc.count || !g_arc.pData) return;
    WCHAR folder[MAX_PATH] = L"Export_Here_Select_Folder";
    OPENFILENAMEW ofn = { sizeof(ofn), g_hWnd };
    ofn.lpstrFilter = L"Folder\0*.*\0"; ofn.lpstrFile = folder; ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_NOVALIDATE | OFN_PATHMUSTEXIST; ofn.lpstrTitle = L"Select Destination Folder";
    if (!GetSaveFileNameW(&ofn)) return;
    WCHAR* ls = wcsrchr(folder, L'\\'); if (ls) *ls = 0;

    WCHAR subDir[MAX_PATH], wTitle[256];
    NarrowToWide(wTitle, g_arc.collTitle, 256);
    for (WCHAR* p = wTitle; *p; p++) if (*p == L':' || *p == L'\\' || *p == L'/') *p = L'_';
    _snwprintf(subDir, MAX_PATH, L"%s\\%s", folder, wTitle);
    CreateDirectoryW(subDir, NULL);

    int ok = 0;
    for (int i = 0; i < g_arc.count; i++) {
        WbcImageEntry* e = &g_arc.images[i];
        WCHAR name[256], out[MAX_PATH];
        NarrowToWide(name, e->filename, 256);
        _snwprintf(out, MAX_PATH, L"%s\\%s", subDir, name);
        if (WriteDataToFile(out, g_arc.pData + e->blockOffset + WBC_DESC_SIZE, e->jpegSize)) ok++;
    }
    WCHAR msg[128]; _snwprintf(msg, 128, L"Exported %d images.", ok);
    MessageBoxW(g_hWnd, msg, g_szAppName, MB_OK);
}

static void DoDefrag(void) {
    if (!g_arc.count || !g_arc.pData) return;
    if (MessageBoxW(g_hWnd, L"Compact archive to save space? This rewrites the file.", g_szAppName, MB_OKCANCEL) != IDOK) return;

    DWORD newSize = WBC_HEADER_SIZE;
    for (int i = 0; i < g_arc.count; i++) newSize += g_arc.images[i].blockSize;
    BYTE* buf = (BYTE*)malloc(newSize);
    if (!buf) return;

    memcpy(buf, g_arc.pData, WBC_HEADER_SIZE);
    DWORD cur = WBC_HEADER_SIZE;
    for (int i = 0; i < g_arc.count; i++) {
        WbcImageEntry* e = &g_arc.images[i];
        memcpy(buf + cur, g_arc.pData + e->blockOffset, e->blockSize);
        BYTE* te = buf + WBC_TABLE_ENTRY_OFF + i * WBC_TABLE_ENTRY_SZ;
        te[0] = (BYTE)cur; te[1] = (BYTE)(cur>>8); te[2] = (BYTE)(cur>>16); te[3] = (BYTE)(cur>>24);
        cur += e->blockSize;
    }

    WCHAR path[MAX_PATH]; lstrcpyW(path, g_arc.path);
    Arc_Close();
    WriteDataToFile(path, buf, newSize);
    free(buf);
    Arc_Open(path);
    MessageBoxW(g_hWnd, L"Defragmentation complete.", g_szAppName, MB_OK);
}

/* ═══════════════════════════════════════════════════════════════════════════
   Menu Bar & Toolbar
   ═══════════════════════════════════════════════════════════════════════════ */

struct MenuBarItem { const WCHAR* label; HMENU hSub; RECT rc; WCHAR mnemonic; };
static MenuBarItem g_mbItems[8];
static int g_mbCount = 0;
static int g_mbHot = -1;
static HMENU g_hMainMenu = NULL;

static HMENU CreateAppMenu(void) {
    if (g_hMainMenu) DestroyMenu(g_hMainMenu);
    g_hMainMenu = CreateMenu();
    g_mbCount = 0;

    HMENU hFile = CreatePopupMenu();
    AppendMenuW(hFile, MF_STRING, IDM_OPEN, L"&Open...\tCtrl+O");
    AppendMenuW(hFile, MF_STRING, IDM_EXPORT_ONE, L"Export &Image...\tCtrl+S");
    AppendMenuW(hFile, MF_STRING, IDM_EXPORT_ALL, L"Export &All...\tCtrl+Shift+S");
    AppendMenuW(hFile, MF_STRING, IDM_DEFRAG, L"&Defragment Archive...");
    AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFile, MF_STRING, IDM_EXIT, L"E&xit");

    HMENU hView = CreatePopupMenu();
    AppendMenuW(hView, MF_STRING | (g_fitWindow ? MF_CHECKED : 0), IDM_FIT_WINDOW, L"&Fit Window\tF");
    AppendMenuW(hView, MF_STRING | (!g_fitWindow ? MF_CHECKED : 0), IDM_ACTUAL_SIZE, L"&Actual Size\t1");
    AppendMenuW(hView, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hView, MF_STRING, IDM_PREV, L"&Previous\tLeft");
    AppendMenuW(hView, MF_STRING, IDM_NEXT, L"&Next\tRight");

    HMENU hTh = CreatePopupMenu();
    AppendMenuW(hTh, MF_STRING | (g_themeMode == 0 ? MF_CHECKED : 0), IDM_THEME_AUTO, L"&Auto");
    AppendMenuW(hTh, MF_STRING | (g_themeMode == 1 ? MF_CHECKED : 0), IDM_THEME_DARK, L"&Dark");
    AppendMenuW(hTh, MF_STRING | (g_themeMode == 2 ? MF_CHECKED : 0), IDM_THEME_LIGHT, L"&Light");
    AppendMenuW(hView, MF_POPUP, (UINT_PTR)hTh, L"&Theme");

    HMENU hHelp = CreatePopupMenu();
    AppendMenuW(hHelp, MF_STRING, IDM_ABOUT, L"&About");

    /* FIX: MSVC does not support compound literals (Type){...} */
    MenuBarItem miFile = { L"&File", hFile, {0}, 'f' };
    g_mbItems[g_mbCount++] = miFile;

    MenuBarItem miView = { L"&View", hView, {0}, 'v' };
    g_mbItems[g_mbCount++] = miView;

    MenuBarItem miHelp = { L"&Help", hHelp, {0}, 'h' };
    g_mbItems[g_mbCount++] = miHelp;

    return g_hMainMenu;
}

static LRESULT CALLBACK MenuBarProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
        HBRUSH hb = CreateSolidBrush(T.toolbarBg); FillRect(hdc, &ps.rcPaint, hb); DeleteObject(hb);
        SetBkMode(hdc, TRANSPARENT);
        HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HGDIOBJ hOld = SelectObject(hdc, hFont);

        /* Calc layout on fly */
        int x = 8;
        for (int i = 0; i < g_mbCount; i++) {
            SIZE sz; GetTextExtentPoint32W(hdc, g_mbItems[i].label, lstrlenW(g_mbItems[i].label), &sz);
            g_mbItems[i].rc.left = x; g_mbItems[i].rc.top = 0;
            g_mbItems[i].rc.right = x + sz.cx + 14; g_mbItems[i].rc.bottom = MENUBAR_H;

            if (i == g_mbHot) {
                HBRUSH hh = CreateSolidBrush(T.tbHov); FillRect(hdc, &g_mbItems[i].rc, hh); DeleteObject(hh);
            }
            SetTextColor(hdc, T.text);
            RECT tr = g_mbItems[i].rc; tr.left += 7;
            DrawTextW(hdc, g_mbItems[i].label, -1, &tr, DT_LEFT|DT_VCENTER|DT_SINGLELINE);
            x = g_mbItems[i].rc.right;
        }
        SelectObject(hdc, hOld);
        HPEN hp = CreatePen(PS_SOLID, 1, T.border); HGDIOBJ hpo = SelectObject(hdc, hp);
        MoveToEx(hdc, 0, MENUBAR_H-1, NULL); LineTo(hdc, 2000, MENUBAR_H-1);
        SelectObject(hdc, hpo); DeleteObject(hp);
        EndPaint(hWnd, &ps); return 0;
    }
    else if (msg == WM_MOUSEMOVE) {
        int x = (short)LOWORD(lParam), y = (short)HIWORD(lParam);
        int oldHot = g_mbHot; g_mbHot = -1;

        /* FIX: Use local POINT variable instead of compound literal */
        POINT pt = { x, y };
        for (int i = 0; i < g_mbCount; i++) {
            if (PtInRect(&g_mbItems[i].rc, pt)) g_mbHot = i;
        }

        if (g_mbHot != oldHot) InvalidateRect(hWnd, NULL, FALSE);
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 }; TrackMouseEvent(&tme);
    }
    else if (msg == WM_MOUSELEAVE) { g_mbHot = -1; InvalidateRect(hWnd, NULL, FALSE); }
    else if (msg == WM_LBUTTONDOWN) {
        if (g_mbHot >= 0) {
            RECT r = g_mbItems[g_mbHot].rc;
            POINT pt = { r.left, r.bottom };
            ClientToScreen(hWnd, &pt);
            TrackPopupMenu(g_mbItems[g_mbHot].hSub, TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, g_hWnd, NULL);
        }
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

struct ToolBtn { int id; const WCHAR* label; int x, w; BOOL hover, pressed; };
static ToolBtn g_tbButtons[] = {
    { TB_OPEN, L"Open", 6, 60 }, { TB_EXPORT_ONE, L"Export", 70, 70 }, { TB_EXPORT_ALL, L"All", 145, 50 },
    { TB_PREV, L"Prev", 205, 60 }, { TB_NEXT, L"Next", 270, 60 }
};

static void PaintToolbar(HDC hdc, const RECT* rc) {
    HBRUSH hb = CreateSolidBrush(T.toolbarBg); FillRect(hdc, rc, hb); DeleteObject(hb);
    HPEN hp = CreatePen(PS_SOLID, 1, T.border); HGDIOBJ hpo = SelectObject(hdc, hp);
    MoveToEx(hdc, rc->left, rc->bottom-1, NULL); LineTo(hdc, rc->right, rc->bottom-1);
    SelectObject(hdc, hpo); DeleteObject(hp);

    SetBkMode(hdc, TRANSPARENT);
    HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT); HGDIOBJ hOld = SelectObject(hdc, hFont);

    for (int i = 0; i < 5; i++) {
        RECT br = { g_tbButtons[i].x, rc->top+2, g_tbButtons[i].x + g_tbButtons[i].w, rc->bottom-3 };
        if (g_tbButtons[i].pressed) {
            HBRUSH bp = CreateSolidBrush(T.tbPress); FillRect(hdc, &br, bp); DeleteObject(bp);
        } else if (g_tbButtons[i].hover) {
            HBRUSH bh = CreateSolidBrush(T.tbHov); FillRect(hdc, &br, bh); DeleteObject(bh);
        }
        SetTextColor(hdc, T.text);
        DrawTextW(hdc, g_tbButtons[i].label, -1, &br, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
    SelectObject(hdc, hOld);
}

/* ═══════════════════════════════════════════════════════════════════════════
   Main Window Painting & Logic
   ═══════════════════════════════════════════════════════════════════════════ */

static void PaintViewer(HDC hdc, const RECT* rc) {
    int w = rc->right - rc->left, h = rc->bottom - rc->top;
    /* Draw Checkerboard */
    for (int y = rc->top; y < rc->bottom; y+=16) {
        for (int x = rc->left; x < rc->right; x+=16) {
            RECT c = {x, y, x+16, y+16};
            if (c.right > rc->right) c.right = rc->right;
            if (c.bottom > rc->bottom) c.bottom = rc->bottom;
            int isLight = ((x-rc->left)/16 + (y-rc->top)/16) & 1;
            HBRUSH b = CreateSolidBrush(isLight ? T.checkerB : T.checkerA); FillRect(hdc, &c, b); DeleteObject(b);
        }
    }

    if (g_selIdx >= 0 && g_arc.images[g_selIdx].hFull) {
        WbcImageEntry* e = &g_arc.images[g_selIdx];
        int dw, dh;
        if (g_fitWindow) {
            double s = (double)w / e->fullW; if ((double)h/e->fullH < s) s = (double)h/e->fullH;
            if (s > 1.0) s = 1.0;
            dw = (int)(e->fullW * s); dh = (int)(e->fullH * s);
        } else {
            dw = (int)(e->fullW * g_zoom); dh = (int)(e->fullH * g_zoom);
        }

        int dx = g_fitWindow ? (w-dw)/2 : (w-dw)/2 - g_scrollX;
        int dy = g_fitWindow ? (h-dh)/2 : (h-dh)/2 - g_scrollY;

        HDC mdc = CreateCompatibleDC(hdc); SelectObject(mdc, e->hFull);
        SetStretchBltMode(hdc, HALFTONE);
        IntersectClipRect(hdc, rc->left, rc->top, rc->right, rc->bottom);
        StretchBlt(hdc, rc->left + dx, rc->top + dy, dw, dh, mdc, 0, 0, e->fullW, e->fullH, SRCCOPY);
        DeleteDC(mdc);
    }
}

static void PaintThumbItem(DRAWITEMSTRUCT* dis) {
    HDC hdc = dis->hDC; RECT rc = dis->rcItem;
    HBRUSH hb = CreateSolidBrush((dis->itemState & ODS_SELECTED) ? T.stripSel : T.stripBg);
    FillRect(hdc, &rc, hb); DeleteObject(hb);
    HPEN hp = CreatePen(PS_SOLID, 1, T.border); HGDIOBJ hpo = SelectObject(hdc, hp);
    MoveToEx(hdc, rc.left, rc.bottom-1, NULL); LineTo(hdc, rc.right, rc.bottom-1);
    SelectObject(hdc, hpo); DeleteObject(hp);

    if (dis->itemID >= (UINT)g_arc.count) return;
    WbcImageEntry* e = &g_arc.images[dis->itemID];

    if (e->hThumb) {
        HDC mdc = CreateCompatibleDC(hdc); SelectObject(mdc, e->hThumb);
        double s = 60.0 / e->thumbW; if (60.0/e->thumbH < s) s = 60.0/e->thumbH;
        int tw = (int)(e->thumbW * s), th = (int)(e->thumbH * s);
        int tx = rc.left + 8 + (60-tw)/2, ty = rc.top + 5 + (60-th)/2;
        StretchBlt(hdc, tx, ty, tw, th, mdc, 0, 0, e->thumbW, e->thumbH, SRCCOPY);
        DeleteDC(mdc);
    }

    SetBkMode(hdc, TRANSPARENT);
    HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT); HGDIOBJ hfo = SelectObject(hdc, hf);
    WCHAR buf[256]; NarrowToWide(buf, e->filename, 256);
    RECT tr = { rc.left + 80, rc.top + 8, rc.right - 4, rc.bottom - 8 };
    SetTextColor(hdc, T.text);
    DrawTextW(hdc, buf, -1, &tr, DT_LEFT|DT_TOP|DT_SINGLELINE|DT_END_ELLIPSIS);
    SelectObject(hdc, hfo);
}

static void UpdateStatusBar(void) {
    WCHAR buf[256];
    if (g_selIdx >= 0) {
        WbcImageEntry* e = &g_arc.images[g_selIdx];
        WCHAR sz[32], ts[64];
        FormatSize(sz, 32, e->jpegSize);
        FormatTimestamp(ts, 64, e->timestamp);
        _snwprintf(buf, 256, L" %d/%d | %dx%d | %s | %s | %d%%", g_selIdx+1, g_arc.count, e->fullW, e->fullH, sz, ts, (int)(g_zoom*100));
    } else lstrcpyW(buf, L" Ready");
    SetWindowTextW(g_hStatus, buf);
}

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        WNDCLASSEXW wc = {sizeof(wc), CS_HREDRAW|CS_VREDRAW, MenuBarProc, 0, 0, g_hInst, LoadCursor(NULL, IDC_ARROW), NULL, NULL, NULL, L"WbcMenuBar", NULL};
        RegisterClassExW(&wc);
        CreateAppMenu();

        g_hMenuBar = CreateWindowExW(0, L"WbcMenuBar", NULL, WS_CHILD|WS_VISIBLE, 0,0,0,0, hWnd, (HMENU)IDC_MENUBAR, g_hInst, NULL);
        g_hList = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_OWNERDRAWFIXED|LBS_NOTIFY, 0,0,0,0, hWnd, (HMENU)IDC_THUMBLIST, g_hInst, NULL);
        g_hStatus = CreateWindowExW(0, L"STATIC", NULL, WS_CHILD|WS_VISIBLE|SS_LEFT|SS_CENTERIMAGE, 0,0,0,0, hWnd, NULL, g_hInst, NULL);
        return 0;
    }
    case WM_SIZE: {
        int w = LOWORD(lParam), h = HIWORD(lParam);
        MoveWindow(g_hMenuBar, 0, 0, w, MENUBAR_H, TRUE);
        MoveWindow(g_hList, 0, MENUBAR_H + TOOLBAR_H, THUMB_STRIP_W, h - MENUBAR_H - TOOLBAR_H - STATUS_H, TRUE);
        MoveWindow(g_hStatus, 0, h - STATUS_H, w, STATUS_H, TRUE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);

        /* Double buffer main paint */
        HDC mdc = CreateCompatibleDC(hdc); HBITMAP mb = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        SelectObject(mdc, mb);

        HBRUSH hb = CreateSolidBrush(T.bg); FillRect(mdc, &rc, hb); DeleteObject(hb);

        RECT tr = { 0, MENUBAR_H, rc.right, MENUBAR_H + TOOLBAR_H };
        PaintToolbar(mdc, &tr);

        RECT vr = { THUMB_STRIP_W, MENUBAR_H + TOOLBAR_H, rc.right, rc.bottom - STATUS_H };
        PaintViewer(mdc, &vr);

        /* Draw status bar manually for theming */
        RECT sr = { 0, rc.bottom - STATUS_H, rc.right, rc.bottom };
        HBRUSH sb = CreateSolidBrush(T.statusBg); FillRect(mdc, &sr, sb); DeleteObject(sb);
        WCHAR stt[256]; GetWindowTextW(g_hStatus, stt, 256);
        SetBkMode(mdc, TRANSPARENT); SetTextColor(mdc, T.statusText);
        RECT str = {4, sr.top, sr.right, sr.bottom};
        HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT); SelectObject(mdc, hf);
        DrawTextW(mdc, stt, -1, &str, DT_LEFT|DT_VCENTER|DT_SINGLELINE);

        BitBlt(hdc, 0, MENUBAR_H, rc.right, rc.bottom - MENUBAR_H, mdc, 0, MENUBAR_H, SRCCOPY);

        DeleteObject(mb); DeleteDC(mdc);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_DRAWITEM: PaintThumbItem((DRAWITEMSTRUCT*)lParam); return TRUE;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT*)lParam)->itemHeight = THUMB_ITEM_H; return TRUE;
    case WM_CTLCOLORLISTBOX: SetBkColor((HDC)wParam, T.stripBg); return (LRESULT)g_hBrStripBg;
    case WM_CTLCOLORSTATIC: SetBkColor((HDC)wParam, T.statusBg); SetTextColor((HDC)wParam, T.statusText); return (LRESULT)g_hBrStatusBg;

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_THUMBLIST && HIWORD(wParam) == LBN_SELCHANGE) SelectImage((int)SendMessageW(g_hList, LB_GETCURSEL, 0, 0));
        else if (id == IDM_OPEN || id == TB_OPEN) DoOpenFile();
        else if (id == IDM_EXPORT_ONE || id == TB_EXPORT_ONE) ExportImage(g_selIdx);
        else if (id == IDM_EXPORT_ALL || id == TB_EXPORT_ALL) ExportAllImages();
        else if (id == IDM_DEFRAG) DoDefrag();
        else if (id == IDM_EXIT || id == IDM_CLOSE) DestroyWindow(hWnd);
        else if (id == IDM_ABOUT) MessageBoxW(hWnd, L"WBC Viewer\nSupports Win32/GDI.", L"About", MB_OK);
        else if (id == IDM_FIT_WINDOW) { ZoomToFit(); InvalidateRect(hWnd, NULL, FALSE); UpdateStatusBar(); }
        else if (id == IDM_ACTUAL_SIZE) { ZoomActualSize(); InvalidateRect(hWnd, NULL, FALSE); UpdateStatusBar(); }
        else if (id == IDM_ZOOM_IN) { g_zoom *= ZOOM_STEP; g_fitWindow = FALSE; InvalidateRect(hWnd, NULL, FALSE); UpdateStatusBar(); }
        else if (id == IDM_ZOOM_OUT) { g_zoom /= ZOOM_STEP; g_fitWindow = FALSE; InvalidateRect(hWnd, NULL, FALSE); UpdateStatusBar(); }
        else if (id == IDM_PREV || id == TB_PREV) NavigateImage(-1);
        else if (id == IDM_NEXT || id == TB_NEXT) NavigateImage(1);
        else if (id == IDM_THEME_AUTO) SetThemeMode(0);
        else if (id == IDM_THEME_DARK) SetThemeMode(1);
        else if (id == IDM_THEME_LIGHT) SetThemeMode(2);
        return 0;
    }

    case WM_MOUSEMOVE: {
        int y = (short)HIWORD(lParam), x = (short)LOWORD(lParam);
        if (y > MENUBAR_H && y < MENUBAR_H + TOOLBAR_H) {
            BOOL chg = FALSE;
            for(int i=0; i<5; i++) {
                int nx = g_tbButtons[i].x, nw = g_tbButtons[i].w;
                BOOL h = (x >= nx && x < nx+nw);
                if (g_tbButtons[i].hover != h) { g_tbButtons[i].hover = h; chg = TRUE; }
            }
            if(chg) InvalidateRect(hWnd, NULL, FALSE);
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 }; TrackMouseEvent(&tme);
        }
        else if (g_dragging && !g_fitWindow) {
            g_scrollX = g_dragScrollX - (x - g_dragStart.x);
            g_scrollY = g_dragScrollY - (y - g_dragStart.y);
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        for(int i=0; i<5; i++) g_tbButtons[i].hover = FALSE;
        InvalidateRect(hWnd, NULL, FALSE); return 0;

    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        ScreenToClient(hWnd, &pt);
        if (pt.y > MENUBAR_H + TOOLBAR_H) {
            RECT rc; GetClientRect(hWnd, &rc);
            int aw = rc.right - THUMB_STRIP_W;
            int ah = rc.bottom - MENUBAR_H - TOOLBAR_H - STATUS_H;
            double nz = (delta > 0) ? g_zoom * ZOOM_STEP : g_zoom / ZOOM_STEP;
            ZoomAroundPoint(nz, pt.x - THUMB_STRIP_W, pt.y - (MENUBAR_H + TOOLBAR_H), aw, ah);
            UpdateStatusBar(); InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int y = (short)HIWORD(lParam), x = (short)LOWORD(lParam);
        if (y > MENUBAR_H && y < MENUBAR_H + TOOLBAR_H) {
            for (int i = 0; i < 5; i++) {
                if (g_tbButtons[i].hover) {
                    g_tbButtons[i].pressed = TRUE; InvalidateRect(hWnd, NULL, FALSE); SetCapture(hWnd);
                }
            }
        }
        else if (x > THUMB_STRIP_W && !g_fitWindow) {
            g_dragging = TRUE;
            /* FIX: explicit assignment instead of cast */
            g_dragStart.x = x;
            g_dragStart.y = y;
            g_dragScrollX = g_scrollX; g_dragScrollY = g_scrollY; SetCapture(hWnd);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        ReleaseCapture(); g_dragging = FALSE;
        for(int i=0; i<5; i++) {
            if(g_tbButtons[i].pressed) {
                g_tbButtons[i].pressed = FALSE; InvalidateRect(hWnd, NULL, FALSE);
                if(g_tbButtons[i].hover) SendMessageW(hWnd, WM_COMMAND, g_tbButtons[i].id, 0);
            }
        }
        return 0;
    }

    case WM_DROPFILES: {
        WCHAR p[MAX_PATH]; DragQueryFileW((HDROP)wParam, 0, p, MAX_PATH);
        Arc_Open(p); DragFinish((HDROP)wParam); return 0;
    }

    case WM_SETTINGCHANGE: {
        if (g_themeMode == 0) {
            ApplyTheme(DetectSystemDarkMode());
        }
        return 0;
    }
    case WM_DESTROY:
        Arc_Close();
        if (g_hBrStripBg) DeleteObject(g_hBrStripBg);
        if (g_hBrStatusBg) DeleteObject(g_hBrStatusBg);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    g_hInst = hInst; OleInitialize(NULL);
    LoadThemeApis();

    /* Auto-detect theme and APPLY IMMEDIATELY to set global hooks */
    BOOL useDark = DetectSystemDarkMode();
    ApplyTheme(useDark);

    /* LOAD THE ICON HERE */
    HICON hIcon = LoadIcon(hInst, MAKEINTRESOURCE(IDI_APPICON));

    /* UPDATE WNDCLASSEXW TO USE hIcon */
    WNDCLASSEXW wc = {
        sizeof(wc),
        CS_HREDRAW | CS_VREDRAW,
        WndProc,
        0, 0,
        hInst,
        hIcon,                       /* Large Icon (Alt+Tab) */
        LoadCursor(NULL, IDC_ARROW),
        NULL, NULL,
        g_szClass,
        hIcon                        /* Small Icon (Taskbar/Titlebar) */
    };

    RegisterClassExW(&wc);

    g_hWnd = CreateWindowExW(WS_EX_APPWINDOW, g_szClass, g_szAppName, WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1024, 720, NULL, NULL, hInst, NULL);

    /* Re-apply theme to window handle now that it exists (handles scrollbars) */
    ApplyTheme(useDark);

    DragAcceptFiles(g_hWnd, TRUE);
    ShowWindow(g_hWnd, nShow);
    UpdateWindow(g_hWnd);

    int argc; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1) Arc_Open(argv[1]);
    LocalFree(argv);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    OleUninitialize(); return 0;
}
