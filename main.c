/* main.c - PDF截转工具 主程序 */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include <mupdf/fitz.h>
#include <mupdf/pdf.h>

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
static int g_pdfW = 0, g_pdfH = 0;
static int g_scrollX = 0, g_scrollY = 0;

/* ===== 前向声明 ===== */
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
void RenderCurrentPage();
void RefreshBubbleList();
void OpenPDF(const wchar_t *path);
void ClosePDF();
void ExportCSV();
void DrawBubbles(HDC hdc, int viewX, int viewY, int viewW, int viewH);

/* ===== WinMain ===== */
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR pCmd, int nShow) {
    g_hInst = hInst;
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"PDFBubbleTool";
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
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

/* ===== 创建菜单 ===== */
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

/* ===== 创建工具栏 ===== */
void CreateToolBar(HWND hwnd) {
    CreateWindowExW(0, L"BUTTON", L"◀ 上一页", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        10, 8, 80, 28, hwnd, (HMENU)ID_BTN_PREV, g_hInst, NULL);
    CreateWindowExW(0, L"BUTTON", L"下一页 ▶", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        95, 8, 80, 28, hwnd, (HMENU)ID_BTN_NEXT, g_hInst, NULL);

    g_hEditPage = CreateWindowExW(0, L"EDIT", L"0/0",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER | ES_READONLY,
        185, 10, 60, 24, hwnd, (HMENU)ID_EDIT_PAGE, g_hInst, NULL);

    CreateWindowExW(0, L"BUTTON", L"−", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        260, 8, 30, 28, hwnd, (HMENU)ID_BTN_ZOOM_OUT, g_hInst, NULL);
    g_hEditZoom = CreateWindowExW(0, L"EDIT", L"100%",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER | ES_READONLY,
        295, 10, 50, 24, hwnd, (HMENU)ID_EDIT_ZOOM, g_hInst, NULL);
    CreateWindowExW(0, L"BUTTON", L"+", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        350, 8, 30, 28, hwnd, (HMENU)ID_BTN_ZOOM_IN, g_hInst, NULL);
    CreateWindowExW(0, L"BUTTON", L"适应窗口", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        390, 8, 75, 28, hwnd, (HMENU)ID_BTN_FIT, g_hInst, NULL);

    CreateWindowExW(0, L"BUTTON", L"🔍 自动提取尺寸", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_DEFPUSHBUTTON,
        480, 8, 130, 28, hwnd, (HMENU)ID_BTN_EXTRACT, g_hInst, NULL);
}

/* ===== 创建气泡列表面板 ===== */
void CreateBubblePanel(HWND hwnd) {
    g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTVIEW", L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
        0, 0, 300, 600, hwnd, (HMENU)ID_LIST_BUBBLES, g_hInst, NULL);

    SendMessageW(g_hList, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);

    LVCOLUMNW col = {0};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;

    col.fmt = LVCFMT_CENTER; col.cx = 45; col.pszText = L"序号";
    ListView_InsertColumn(g_hList, 0, &col);

    col.fmt = LVCFMT_CENTER; col.cx = 45; col.pszText = L"页码";
    ListView_InsertColumn(g_hList, 1, &col);

    col.fmt = LVCFMT_LEFT; col.cx = 150; col.pszText = L"尺寸文本";
    ListView_InsertColumn(g_hList, 2, &col);

    col.fmt = LVCFMT_CENTER; col.cx = 55; col.pszText = L"X坐标";
    ListView_InsertColumn(g_hList, 3, &col);
}

/* ===== 创建状态栏 ===== */
void CreateStatusBar(HWND hwnd) {
    g_hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0, hwnd, (HMENU)ID_STATUSBAR, g_hInst, NULL);
    SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);

    int parts[] = {400, 700, -1};
    SendMessageW(g_hStatus, SB_SETPARTS, 3, (LPARAM)parts);
    SendMessageW(g_hStatus, SB_SETTEXTW, 0, (LPARAM)L"就绪 - 请打开PDF文件");
}

/* ===== 窗口布局 ===== */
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

/* ===== 打开 PDF ===== */
void OpenPDF(const wchar_t *path) {
    ClosePDF();
    lstrcpynW(g_pdfPath, path, MAX_PATH);

    g_fzCtx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!g_fzCtx) {
        MessageBoxW(g_hMain, L"MuPDF 初始化失败", L"错误", MB_ICONERROR);
        return;
    }

    char pathUtf8[MAX_PATH * 4];
    WideCharToMultiByte(CP_UTF8, 0, path, -1, pathUtf8, sizeof(pathUtf8), NULL, NULL);

    fz_try(g_fzCtx) {
        g_fzDoc = fz_open_document(g_fzCtx, pathUtf8);
        g_pageCount = fz_count_pages(g_fzCtx, g_fzDoc);
        g_curPage = 0;
    }
    fz_catch(g_fzCtx) {
        MessageBoxW(g_hMain, L"无法打开PDF文件，请检查文件是否损坏。", L"错误", MB_ICONERROR);
        ClosePDF();
        return;
    }

    layer_init(&g_layer);
    int count = pdf_extract_dimensions(path, &g_layer);

    wchar_t status[256];
    wsprintfW(status, L"已打开: %s  |  共 %d 页  |  自动提取 %d 条尺寸标注",
        path, g_pageCount, count);
    SendMessageW(g_hStatus, SB_SETTEXTW, 0, (LPARAM)status);

    RenderCurrentPage();
    RefreshBubbleList();
    InvalidateRect(g_hMain, NULL, TRUE);
}

/* ===== 关闭 PDF ===== */
void ClosePDF() {
    if (g_hPageBmp) { DeleteObject(g_hPageBmp); g_hPageBmp = NULL; }
    if (g_fzDoc) { fz_drop_document(g_fzCtx, g_fzDoc); g_fzDoc = NULL; }
    if (g_fzCtx) { fz_drop_context(g_fzCtx); g_fzCtx = NULL; }
    g_pageCount = 0;
    g_curPage = 0;
    g_zoom = 1.0;
    layer_free(&g_layer);
}

/* ===== 渲染当前 PDF 页面到 HBITMAP ===== */
void RenderCurrentPage() {
    if (!g_fzCtx || !g_fzDoc || g_curPage < 0 || g_curPage >= g_pageCount)
        return;

    if (g_hPageBmp) { DeleteObject(g_hPageBmp); g_hPageBmp = NULL; }

    fz_try(g_fzCtx) {
        fz_page *page = fz_load_page(g_fzCtx, g_fzDoc, g_curPage);
        fz_rect bounds = fz_page_bounds(g_fzCtx, page);
        g_pdfW = (int)(bounds.x1 - bounds.x0);
        g_pdfH = (int)(bounds.y1 - bounds.y0);

        float scale = (float)(g_zoom * 96.0 / 72.0);
        fz_matrix ctm = fz_scale(scale, scale);

        fz_pixmap *pixmap = fz_new_pixmap_from_page(g_fzCtx, page, ctm,
            fz_device_bgr(g_fzCtx), 0);

        g_imgW = pixmap->w;
        g_imgH = pixmap->h;

        BITMAPINFO bmi = {0};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = g_imgW;
        bmi.bmiHeader.biHeight = -g_imgH;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void *bits = NULL;
        HDC hdc = GetDC(g_hMain);
        g_hPageBmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
        ReleaseDC(g_hMain, hdc);

        if (g_hPageBmp && bits) {
            memcpy(bits, pixmap->samples, (size_t)g_imgW * g_imgH * 4);
        }

        fz_drop_pixmap(g_fzCtx, pixmap);
        fz_drop_page(g_fzCtx, page);
    }
    fz_catch(g_fzCtx) { }

    wchar_t pageText[32];
    wsprintfW(pageText, L"%d/%d", g_curPage + 1, g_pageCount);
    SetWindowTextW(g_hEditPage, pageText);

    wchar_t zoomText[16];
    wsprintfW(zoomText, L"%d%%", (int)(g_zoom * 100));
    SetWindowTextW(g_hEditZoom, zoomText);
}

/* ===== 刷新气泡列表 ===== */
void RefreshBubbleList() {
    ListView_DeleteAllItems(g_hList);

    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        LVITEMW lvi = {0};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = (int)i;

        wchar_t buf[64];
        wsprintfW(buf, L"%d", b->seq > 0 ? b->seq : b->no);
        lvi.pszText = buf;
        ListView_InsertItem(g_hList, &lvi);

        wsprintfW(buf, L"%d", b->page);
        ListView_SetItemText(g_hList, (int)i, 1, buf);

        wchar_t wText[BUB_TEXT_MAX];
        MultiByteToWideChar(CP_UTF8, 0, b->text, -1, wText, BUB_TEXT_MAX);
        ListView_SetItemText(g_hList, (int)i, 2, wText);

        wsprintfW(buf, L"%.1f", b->x);
        ListView_SetItemText(g_hList, (int)i, 3, buf);
    }
}

/* ===== 导出 CSV ===== */
void ExportCSV() {
    if (g_layer.n == 0) {
        MessageBoxW(g_hMain, L"没有可导出的标注数据。", L"提示", MB_ICONWARNING);
        return;
    }

    wchar_t szFile[MAX_PATH] = L"尺寸标注.csv";
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = L"CSV 文件 (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = L"csv";

    if (!GetSaveFileNameW(&ofn)) return;

    HANDLE hFile = CreateFileW(szFile, GENERIC_WRITE, 0, NULL,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        MessageBoxW(g_hMain, L"无法创建文件。", L"错误", MB_ICONERROR);
        return;
    }

    unsigned char bom[] = {0xEF, 0xBB, 0xBF};
    DWORD written;
    WriteFile(hFile, bom, 3, &written, NULL);

    const char *header = "序号,页码,尺寸文本,公称值,上偏差,下偏差,X坐标,Y坐标\n";
    WriteFile(hFile, header, (DWORD)strlen(header), &written, NULL);

    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        DimRecord rec;
        dim_parse(b->text, &rec);

        char line[512];
        snprintf(line, sizeof(line), "%d,%d,\"%s\",%.4f,%.4f,%.4f,%.1f,%.1f\n",
            b->seq > 0 ? b->seq : b->no,
            b->page,
            b->text,
            rec.nominal, rec.upper, rec.lower,
            b->x, b->y);
        WriteFile(hFile, line, (DWORD)strlen(line), &written, NULL);
    }

    CloseHandle(hFile);

    wchar_t msg[256];
    wsprintfW(msg, L"已导出 %d 条标注到:\n%s", (int)g_layer.n, szFile);
    MessageBoxW(g_hMain, msg, L"导出成功", MB_ICONINFORMATION);
}

/* ===== 在 PDF 视图上绘制气泡 ===== */
void DrawBubbles(HDC hdc, int viewX, int viewY, int viewW, int viewH) {
    if (!g_hPageBmp) return;

    double scaleX = (double)g_imgW / g_pdfW * g_zoom;
    double scaleY = (double)g_imgH / g_pdfH * g_zoom;

    HPEN hPen = CreatePen(PS_SOLID, 2, RGB(255, 0, 0));
    HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
    HBRUSH hBrush = CreateSolidBrush(RGB(255, 80, 80));
    HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, hBrush);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));

    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        if (b->page != g_curPage + 1) continue;

        int sx = viewX + (int)(b->x * scaleX) - g_scrollX;
        int sy = viewY + (int)(b->y * scaleY) - g_scrollY;

        if (sx < viewX - 50 || sx > viewX + viewW + 50 ||
            sy < viewY - 50 || sy > viewY + viewH + 50) continue;

        int radius = 15;
        Ellipse(hdc, sx - radius, sy - radius, sx + radius, sy + radius);

        wchar_t buf[16];
        wsprintfW(buf, L"%d", b->seq > 0 ? b->seq : b->no);
        DrawTextW(hdc, buf, -1, &(RECT){sx - radius, sy - radius, sx + radius, sy + radius},
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(hdc, hOldPen);
    SelectObject(hdc, hOldBrush);
    DeleteObject(hPen);
    DeleteObject(hBrush);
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
