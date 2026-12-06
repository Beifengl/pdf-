/* main.c - PDF 截转工具 主程序 */
#define UNICODE
#define _UNICODE
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include <mupdf/fitz.h>

#include "bubble.h"
#include "pdf_extract.h"

/* ===== 控件 ID ===== */
#define ID_MENU_OPEN      1001
#define ID_MENU_EXPORT    1002
#define ID_MENU_EXIT      1003
#define ID_MENU_RENUM     1004
#define ID_MENU_CLEAR     1005
#define ID_BTN_EXTRACT    2001
#define ID_BTN_PREV       2002
#define ID_BTN_NEXT       2003
#define ID_BTN_ZOOM_IN    2004
#define ID_BTN_ZOOM_OUT   2005
#define ID_BTN_FIT        2006
#define ID_EDIT_PAGE      2007
#define ID_EDIT_ZOOM      2008
#define ID_LIST_BUBBLES   3001
#define ID_STATUSBAR      4001

/* ===== 全局状态 ===== */
static HINSTANCE g_hInst;
static HWND g_hMain, g_hList, g_hStatus, g_hEditPage, g_hEditZoom;
static BubbleLayer g_layer;
static wchar_t g_pdfPath[MAX_PATH] = {0};

/* MuPDF 渲染相关 */
static fz_context *g_fzCtx = NULL;
static fz_document *g_fzDoc = NULL;
static HBITMAP g_hPageBmp = NULL;
static int g_curPage = 0;
static int g_pageCount = 0;
static double g_zoom = 1.0;
static int g_imgW = 0, g_imgH = 0;
static double g_pdfX0 = 0, g_pdfY0 = 0;
static double g_pdfW = 0, g_pdfH = 0;

/* ===== 前置声明 ===== */
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
void CreateMenuBar(HWND);
void CreateToolBar(HWND);
void CreateBubblePanel(HWND);
void CreateStatusBar(HWND);
void LayoutChildren(HWND);
void OpenPDF(const wchar_t *path);
void ClosePDF(void);
void RenderCurrentPage(void);
void RefreshBubbleList(void);
void ExportCSV(void);
void DrawBubbles(HDC hdc, int viewX, int viewY, int viewW, int viewH);

/* ===== WinMain ===== */
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR pCmd, int nShow) {
    (void)hPrev; (void)pCmd;
    g_hInst = hInst;

    WNDCLASSW wc = {0};
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"PDFBubbleTool";
    wc.hIcon         = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassW(&wc);

    InitCommonControls();

    g_hMain = CreateWindowExW(0, L"PDFBubbleTool",
        L"PDF截转工具 - 矢量PDF尺寸气泡标注",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1200, 800,
        NULL, NULL, hInst, NULL);

    ShowWindow(g_hMain, nShow);
    UpdateWindow(g_hMain);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

/* ===== 窗口过程 ===== */
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateMenuBar(hwnd);
        CreateToolBar(hwnd);
        CreateBubblePanel(hwnd);
        CreateStatusBar(hwnd);
        layer_init(&g_layer);
        return 0;

    case WM_SIZE:
        LayoutChildren(hwnd);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lParam;
        mmi->ptMinTrackSize.x = 900;
        mmi->ptMinTrackSize.y = 600;
        return 0;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_MENU_OPEN: {
            wchar_t szFile[MAX_PATH] = {0};
            OPENFILENAMEW ofn = {0};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = L"PDF 文件 (*.pdf)\0*.pdf\0所有文件 (*.*)\0*.*\0";
            ofn.lpstrFile = szFile;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) {
                OpenPDF(szFile);
            }
            break;
        }
        case ID_MENU_EXPORT:
            ExportCSV();
            break;
        case ID_MENU_RENUM:
            layer_renumber(&g_layer);
            RefreshBubbleList();
            InvalidateRect(hwnd, NULL, TRUE);
            break;
        case ID_MENU_CLEAR:
            layer_free(&g_layer);
            layer_init(&g_layer);
            RefreshBubbleList();
            InvalidateRect(hwnd, NULL, TRUE);
            break;
        case ID_MENU_EXIT:
            PostQuitMessage(0);
            break;

        case ID_BTN_PREV:
            if (g_curPage > 0) {
                g_curPage--;
                RenderCurrentPage();
                RefreshBubbleList();
                InvalidateRect(hwnd, NULL, TRUE);
            }
            break;
        case ID_BTN_NEXT:
            if (g_curPage < g_pageCount - 1) {
                g_curPage++;
                RenderCurrentPage();
                RefreshBubbleList();
                InvalidateRect(hwnd, NULL, TRUE);
            }
            break;
        case ID_BTN_ZOOM_IN:
            g_zoom *= 1.2;
            RenderCurrentPage();
            InvalidateRect(hwnd, NULL, TRUE);
            break;
        case ID_BTN_ZOOM_OUT:
            g_zoom /= 1.2;
            if (g_zoom < 0.1) g_zoom = 0.1;
            RenderCurrentPage();
            InvalidateRect(hwnd, NULL, TRUE);
            break;
        case ID_BTN_FIT: {
            /* 适应视图宽度 */
            RECT rc;
            GetClientRect(hwnd, &rc);
            int viewW = rc.right - 300;
            int viewH = rc.bottom - 45 - 25;
            if (g_pdfW > 0 && g_pdfH > 0) {
                double zw = (double)viewW / g_pdfW;
                double zh = (double)viewH / g_pdfH;
                g_zoom = zw < zh ? zw : zh;
                if (g_zoom > 4.0) g_zoom = 4.0;
                if (g_zoom < 0.1) g_zoom = 0.1;
            }
            RenderCurrentPage();
            InvalidateRect(hwnd, NULL, TRUE);
            break;
        }
        case ID_BTN_EXTRACT:
            if (g_fzDoc) {
                layer_free(&g_layer);
                layer_init(&g_layer);
                int count = pdf_extract_dimensions(g_pdfPath, &g_layer);
                wchar_t status[128];
                wsprintfW(status, L"自动提取完成，共 %d 条标注", count);
                SendMessageW(g_hStatus, SB_SETTEXTW, 0, (LPARAM)status);
                RefreshBubbleList();
                InvalidateRect(hwnd, NULL, TRUE);
            }
            break;
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rc;
        GetClientRect(hwnd, &rc);
        int viewX = 0;
        int viewY = 45;
        int viewW = rc.right - 300;
        int viewH = rc.bottom - 45 - 25;

        FillRect(hdc, &rc, (HBRUSH)(COLOR_WINDOW + 1));

        if (g_hPageBmp) {
            DrawBubbles(hdc, viewX, viewY, viewW, viewH);
        } else {
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(120, 120, 120));
            const wchar_t *hint = L"请通过「文件 → 打开PDF」载入图纸";
            DrawTextW(hdc, hint, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        ClosePDF();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/* ===== UI 构建 ===== */

void CreateMenuBar(HWND hwnd) {
    HMENU hMenu = CreateMenu();
    HMENU hFile = CreatePopupMenu();
    AppendMenuW(hFile, MF_STRING, ID_MENU_OPEN, L"打开PDF(&O)\tCtrl+O");
    AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFile, MF_STRING, ID_MENU_EXPORT, L"导出CSV(&E)\tCtrl+E");
    AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFile, MF_STRING, ID_MENU_EXIT, L"退出(&X)");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hFile, L"文件(&F)");

    HMENU hEdit = CreatePopupMenu();
    AppendMenuW(hEdit, MF_STRING, ID_MENU_RENUM, L"重新编号(&R)");
    AppendMenuW(hEdit, MF_STRING, ID_MENU_CLEAR, L"清空标注(&C)");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hEdit, L"编辑(&E)");

    SetMenu(hwnd, hMenu);
}

void CreateToolBar(HWND hwnd) {
    CreateWindowExW(0, L"BUTTON", L"◀ 上一页", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        10, 8, 80, 28, hwnd, (HMENU)ID_BTN_PREV, g_hInst, NULL);
    CreateWindowExW(0, L"BUTTON", L"下一页 ▶", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        95, 8, 80, 28, hwnd, (HMENU)ID_BTN_NEXT, g_hInst, NULL);

    g_hEditPage = CreateWindowExW(0, L"EDIT", L"0/0",
        WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_READONLY,
        185, 10, 60, 24, hwnd, (HMENU)ID_EDIT_PAGE, g_hInst, NULL);

    CreateWindowExW(0, L"BUTTON", L"−", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        260, 8, 30, 28, hwnd, (HMENU)ID_BTN_ZOOM_OUT, g_hInst, NULL);
    g_hEditZoom = CreateWindowExW(0, L"EDIT", L"100%",
        WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_READONLY,
        295, 10, 50, 24, hwnd, (HMENU)ID_EDIT_ZOOM, g_hInst, NULL);
    CreateWindowExW(0, L"BUTTON", L"+", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        350, 8, 30, 28, hwnd, (HMENU)ID_BTN_ZOOM_IN, g_hInst, NULL);
    CreateWindowExW(0, L"BUTTON", L"适应窗口", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        390, 8, 75, 28, hwnd, (HMENU)ID_BTN_FIT, g_hInst, NULL);

    CreateWindowExW(0, L"BUTTON", L"🔍 自动提取尺寸",
        WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON|BS_DEFPUSHBUTTON,
        480, 8, 130, 28, hwnd, (HMENU)ID_BTN_EXTRACT, g_hInst, NULL);
}

void CreateBubblePanel(HWND hwnd) {
    g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTVIEW", L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
        0, 0, 300, 600, hwnd, (HMENU)ID_LIST_BUBBLES, g_hInst, NULL);

    SendMessageW(g_hList, WM_SETFONT,
                 (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);

    LVCOLUMNW col = {0};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;

    col.fmt = LVCFMT_CENTER; col.cx = 45; col.pszText = L"序号";
    ListView_InsertColumn(g_hList, 0, &col);
    col.fmt = LVCFMT_CENTER; col.cx = 45; col.pszText = L"页码";
    ListView_InsertColumn(g_hList, 1, &col);
    col.fmt = LVCFMT_LEFT;   col.cx = 150; col.pszText = L"尺寸文本";
    ListView_InsertColumn(g_hList, 2, &col);
    col.fmt = LVCFMT_CENTER; col.cx = 55; col.pszText = L"X坐标";
    ListView_InsertColumn(g_hList, 3, &col);
}

void CreateStatusBar(HWND hwnd) {
    g_hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0, hwnd, (HMENU)ID_STATUSBAR, g_hInst, NULL);
    SendMessageW(g_hStatus, WM_SETFONT,
                 (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    int parts[] = {400, 700, -1};
    SendMessageW(g_hStatus, SB_SETPARTS, 3, (LPARAM)parts);
    SendMessageW(g_hStatus, SB_SETTEXTW, 0, (LPARAM)L"就绪 - 请打开PDF文件");
}

void LayoutChildren(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;

    SendMessageW(g_hStatus, WM_SIZE, 0, 0);
    RECT rcStatus;
    GetWindowRect(g_hStatus, &rcStatus);
    int statusH = rcStatus.bottom - rcStatus.top;

    int listW = 300;
    MoveWindow(g_hList, w - listW, 45, listW - 5, h - 45 - statusH - 5, TRUE);
}

/* ===== PDF 生命周期 ===== */

void OpenPDF(const wchar_t *path) {
    ClosePDF();
    lstrcpynW(g_pdfPath, path, MAX_PATH);

    g_fzCtx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!g_fzCtx) {
        MessageBoxW(g_hMain, L"MuPDF 上下文创建失败", L"错误", MB_ICONERROR);
        return;
    }

    char pathUtf8[2048] = {0};
    if (!WideCharToMultiByte(CP_UTF8, 0, path, -1,
                             pathUtf8, (int)sizeof(pathUtf8), NULL, NULL)) {
        MessageBoxW(g_hMain, L"路径编码转换失败", L"错误", MB_ICONERROR);
        ClosePDF();
        return;
    }

    int ok = 0;
    fz_try(g_fzCtx) {
        g_fzDoc = fz_open_document(g_fzCtx, pathUtf8);
        g_pageCount = fz_count_pages(g_fzCtx, g_fzDoc);
        g_curPage = 0;
        ok = 1;
    }
    fz_catch(g_fzCtx) {
        MessageBoxW(g_hMain, L"无法打开PDF文件", L"错误", MB_ICONERROR);
    }

    if (!ok) {
        ClosePDF();
        return;
    }

    layer_init(&g_layer);
    RenderCurrentPage();
    RefreshBubbleList();

    wchar_t status[512];
    wsprintfW(status, L"已载入：%s   共 %d 页", path, g_pageCount);
    SendMessageW(g_hStatus, SB_SETTEXTW, 0, (LPARAM)status);

    InvalidateRect(g_hMain, NULL, TRUE);
}

void ClosePDF(void) {
    if (g_hPageBmp) { DeleteObject(g_hPageBmp); g_hPageBmp = NULL; }
    if (g_fzDoc)    { fz_drop_document(g_fzCtx, g_fzDoc); g_fzDoc = NULL; }
    if (g_fzCtx)    { fz_drop_context(g_fzCtx); g_fzCtx = NULL; }

    g_pageCount = 0;
    g_curPage = 0;
    g_zoom = 1.0;
    g_imgW = g_imgH = 0;
    g_pdfW = g_pdfH = 0;

    layer_free(&g_layer);
    layer_init(&g_layer);

    if (g_hList) {
        ListView_DeleteAllItems(g_hList);
    }
}

/* ===== 渲染 ===== */

void RenderCurrentPage(void) {
    if (!g_fzDoc || g_curPage < 0 || g_curPage >= g_pageCount) return;
    if (g_hPageBmp) { DeleteObject(g_hPageBmp); g_hPageBmp = NULL; }

    fz_try(g_fzCtx) {
        fz_page *page = fz_load_page(g_fzCtx, g_fzDoc, g_curPage);
        fz_rect bounds = fz_bound_page(g_fzCtx, page);

        g_pdfX0 = bounds.x0;
        g_pdfY0 = bounds.y0;
        g_pdfW  = bounds.x1 - bounds.x0;
        g_pdfH  = bounds.y1 - bounds.y0;

        g_imgW = (int)(g_pdfW * g_zoom + 0.5);
        g_imgH = (int)(g_pdfH * g_zoom + 0.5);
        if (g_imgW <= 0 || g_imgH <= 0) {
            fz_drop_page(g_fzCtx, page);
            return;
        }

        BITMAPINFO bmi = {0};
        bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth       = g_imgW;
        bmi.bmiHeader.biHeight      = -g_imgH;      /* top-down */
        bmi.bmiHeader.biPlanes      = 1;
        bmi.bmiHeader.biBitCount    = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void *bits = NULL;
        HDC hdcScreen = GetDC(g_hMain);
        g_hPageBmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS,
                                      &bits, NULL, 0);
        ReleaseDC(g_hMain, hdcScreen);

        if (g_hPageBmp && bits) {
            fz_irect bbox = { 0, 0, g_imgW, g_imgH };

            fz_pixmap *pixmap = fz_new_pixmap_with_bbox_and_data(
                g_fzCtx, fz_device_bgr(g_fzCtx),
                bbox, NULL, 1, (unsigned char *)bits);

            fz_clear_pixmap_with_value(g_fzCtx, pixmap, 0xFF);

            fz_matrix ctm = fz_scale((float)g_zoom, (float)g_zoom);
            ctm = fz_pre_translate(ctm, (float)-bounds.x0, (float)-bounds.y0);

            fz_device *drawDev = fz_new_draw_device(g_fzCtx, fz_identity, pixmap);
            fz_run_page(g_fzCtx, page, drawDev, ctm, NULL);
            fz_close_device(g_fzCtx, drawDev);
            fz_drop_device(g_fzCtx, drawDev);

            fz_drop_pixmap(g_fzCtx, pixmap);
        }

        fz_drop_page(g_fzCtx, page);
    }
    fz_catch(g_fzCtx) {
        if (g_hPageBmp) { DeleteObject(g_hPageBmp); g_hPageBmp = NULL; }
    }

    wchar_t pageText[32];
    wsprintfW(pageText, L"%d/%d", g_curPage + 1, g_pageCount);
    SetWindowTextW(g_hEditPage, pageText);

    wchar_t zoomText[32];
    wsprintfW(zoomText, L"%d%%", (int)(g_zoom * 100));
    SetWindowTextW(g_hEditZoom, zoomText);
}

/* ===== 列表刷新 ===== */

void RefreshBubbleList(void) {
    if (!g_hList) return;
    ListView_DeleteAllItems(g_hList);

    int row = 0;
    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        if (b->page != g_curPage + 1) continue;

        wchar_t wText[BUB_TEXT_MAX] = {0};
        MultiByteToWideChar(CP_UTF8, 0, b->text, -1, wText, BUB_TEXT_MAX);

        wchar_t buf[64];

        LVITEMW item = {0};
        item.mask   = LVIF_TEXT;
        item.iItem  = row;
        wsprintfW(buf, L"%d", b->seq ? b->seq : b->no);
        item.pszText = buf;
        ListView_InsertItem(g_hList, &item);

        wsprintfW(buf, L"%d", b->page);
        ListView_SetItemText(g_hList, row, 1, buf);
        ListView_SetItemText(g_hList, row, 2, wText);
        wsprintfW(buf, L"%.1f", b->x);
        ListView_SetItemText(g_hList, row, 3, buf);

        row++;
    }
}

/* ===== CSV 导出 ===== */

static void csv_escape(char *out, size_t outsz, const char *in) {
    if (!out || outsz == 0) return;
    if (!in) { out[0] = '\0'; return; }

    int needQuote = 0;
    for (const char *p = in; *p; ++p) {
        if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') {
            needQuote = 1;
            break;
        }
    }

    size_t oi = 0;
    if (needQuote && oi < outsz - 1) out[oi++] = '"';
    for (const char *p = in; *p && oi < outsz - 4; ++p) {
        if (*p == '"') {
            out[oi++] = '"';
            out[oi++] = '"';
        } else {
            out[oi++] = *p;
        }
    }
    if (needQuote && oi < outsz - 1) out[oi++] = '"';
    out[oi] = '\0';
}

void ExportCSV(void) {
    if (g_layer.n == 0) {
        MessageBoxW(g_hMain, L"当前没有可导出的标注", L"提示", MB_ICONINFORMATION);
        return;
    }

    wchar_t filePath[MAX_PATH];
    lstrcpynW(filePath, g_pdfPath, MAX_PATH);
    wchar_t *dot = wcsrchr(filePath, L'.');
    if (dot && dot > wcsrchr(filePath, L'\\')) wcscpy(dot, L"_尺寸标注.csv");
    else wcscat(filePath, L"_尺寸标注.csv");

    HANDLE hFile = CreateFileW(filePath, GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        MessageBoxW(g_hMain, L"无法创建CSV文件", L"错误", MB_ICONERROR);
        return;
    }

    DWORD written;
    const unsigned char bom[] = {0xEF, 0xBB, 0xBF};
    WriteFile(hFile, bom, 3, &written, NULL);

    const char *header = "序号,页码,尺寸文本,X坐标,Y坐标\n";
    WriteFile(hFile, header, (DWORD)strlen(header), &written, NULL);

    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        char esc[BUB_TEXT_MAX * 2 + 8];
        csv_escape(esc, sizeof(esc), b->text);

        char line[BUB_TEXT_MAX * 2 + 128];
        _snprintf(line, sizeof(line), "%d,%d,%s,%.2f,%.2f\n",
                  b->seq ? b->seq : b->no, b->page, esc, b->x, b->y);
        line[sizeof(line) - 1] = '\0';
        WriteFile(hFile, line, (DWORD)strlen(line), &written, NULL);
    }

    CloseHandle(hFile);

    wchar_t msg[MAX_PATH + 64];
    wsprintfW(msg, L"导出成功！\n%s", filePath);
    MessageBoxW(g_hMain, msg, L"提示", MB_ICONINFORMATION);
}

/* ===== 绘制：页面 + 气泡 ===== */

void DrawBubbles(HDC hdc, int viewX, int viewY, int viewW, int viewH) {
    if (!g_hPageBmp) return;

    int ox = viewX + (viewW - g_imgW) / 2;
    int oy = viewY + (viewH - g_imgH) / 2;
    if (ox < viewX) ox = viewX;
    if (oy < viewY) oy = viewY;

    /* 1) 贴页面位图 */
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP oldBmp = (HBITMAP)SelectObject(mem, g_hPageBmp);
    BitBlt(hdc, ox, oy, g_imgW, g_imgH, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteDC(mem);

    /* 2) 叠加气泡（页面按左上对齐，故仍需裁剪掉超出部分） */
    HRGN clip = CreateRectRgn(viewX, viewY, viewX + viewW, viewY + viewH);
    SelectClipRgn(hdc, clip);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(220, 30, 30));
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(220, 30, 30));
    HPEN oldPen = SelectObject(hdc, pen);
    HBRUSH oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    HFONT oldFont = (HFONT)SelectObject(hdc, GetStockObject(DEFAULT_GUI_FONT));

    const int R = 14;

    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        if (b->page != g_curPage + 1) continue;

        /* PDF 坐标 → 屏幕坐标 */
        int sx = ox + (int)((b->x - g_pdfX0) * g_zoom);
        int sy = oy + g_imgH - (int)((b->y - g_pdfY0) * g_zoom);

        if (sx + R < viewX || sx - R > viewX + viewW) continue;
        if (sy + R < viewY || sy - R > viewY + viewH) continue;

        Ellipse(hdc, sx - R, sy - R, sx + R, sy + R);

        wchar_t num[16];
        wsprintfW(num, L"%d", b->seq ? b->seq : b->no);
        RECT tr = { sx - R, sy - R, sx + R, sy + R };
        DrawTextW(hdc, num, -1, &tr,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);

    SelectClipRgn(hdc, NULL);
    DeleteObject(clip);
}
