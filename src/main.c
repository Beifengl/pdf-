/* main.c - PDF截转工具 主程序 (完整版) */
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
static int g_curPage = 0;       /* 当前页 (0-based) */
static int g_pageCount = 0;
static double g_zoom = 1.0;
static int g_imgW = 0, g_imgH = 0; /* 渲染后的像素尺寸 */
static int g_pdfW = 0, g_pdfH = 0; /* PDF 原始点尺寸 */
static int g_scrollX = 0, g_scrollY = 0;

/* ===== 函数前置声明 (解决模块顺序问题) ===== */
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
void CreateMenuBar(HWND hwnd);
void CreateToolBar(HWND hwnd);
void CreateBubblePanel(HWND hwnd);
void CreateStatusBar(HWND hwnd);
void LayoutChildren(HWND hwnd);
void OpenPDF(const wchar_t *path);
void ClosePDF();
void RenderCurrentPage();
void RefreshBubbleList();
void ExportCSV();
void DrawBubbles(HDC hdc, int viewX, int viewY, int viewW, int viewH);

/* ===== WinMain 入口 ===== */
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR pCmd, int nShow) {
    g_hInst = hInst;
    
    // 注册窗口类
    WNDCLASSW wc = {0};
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"PDFBubbleTool";
    wc.hIcon         = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassW(&wc);

    // 初始化通用控件
    InitCommonControls();

    // 创建主窗口
    g_hMain = CreateWindowExW(0, L"PDFBubbleTool",
        L"PDF截转工具 - 矢量PDF尺寸气泡标注",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1200, 800,
        NULL, NULL, hInst, NULL);

    ShowWindow(g_hMain, nShow);
    UpdateWindow(g_hMain);

    // 消息循环
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

/* ===== 窗口过程 (完整补全) ===== */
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
        
        /* 工具栏按钮 */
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
        case ID_BTN_FIT:
            // 简单适应宽度
            g_zoom = 1.0; 
            RenderCurrentPage();
            InvalidateRect(hwnd, NULL, TRUE);
            break;
        case ID_BTN_EXTRACT:
            if (g_fzDoc) {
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
        
        // 获取绘图区域 (排除工具栏和列表)
        RECT rc;
        GetClientRect(hwnd, &rc);
        int viewX = 0;
        int viewY = 45; // 工具栏高度
        int viewW = rc.right - 300; // 减去右侧列表宽度
        int viewH = rc.bottom - 45 - 25; // 减去工具栏和状态栏

        // 绘制背景
        FillRect(hdc, &rc, (HBRUSH)(COLOR_WINDOW + 1));

        // 绘制 PDF 页面和气泡
        if (g_hPageBmp) {
            DrawBubbles(hdc, viewX, viewY, viewW, viewH);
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

/* ===== 以下为实现细节 ===== */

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

    CreateWindowExW(0, L"BUTTON", L"🔍 自动提取尺寸", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON|BS_DEFPUSHBUTTON,
        480, 8, 130, 28, hwnd, (HMENU)ID_BTN_EXTRACT, g_hInst, NULL);
}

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

void CreateStatusBar(HWND hwnd) {
    g_hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0, hwnd, (HMENU)ID_STATUSBAR, g_hInst, NULL);
    SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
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

void OpenPDF(const wchar_t *path) {
    ClosePDF();
    lstrcpynW(g_pdfPath, path, MAX_PATH);

    g_fzCtx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!g_fzCtx) return;

    char pathUtf8[MAX_PATH * 4];
    WideCharToMultiByte(CP_UTF8, 0, path, -1, pathUtf8, sizeof(pathUtf8), NULL, NULL);

    fz_try(g_fzCtx) {
        g_fzDoc = fz_open_document(g_fzCtx, pathUtf8);
        g_pageCount = fz_count_pages(g_fzCtx, g_fzDoc);
        g_curPage = 0;
    }
    fz_catch(g_fzCtx) {
        MessageBoxW(g_hMain, L"无法打开PDF文件", L"错误", MB_ICONERROR);
        ClosePDF();
        return;
    }

    layer_init(&g_layer);
    RenderCurrentPage();
    RefreshBubbleList();
    InvalidateRect(g_hMain, NULL, TRUE);
}

void ClosePDF() {
    if (g_hPageBmp) { DeleteObject(g_hPageBmp); g_hPageBmp = NULL; }
    if (g_fzDoc) { fz_drop_document(g_fzCtx, g_fzDoc); g_fzDoc = NULL; }
    if (g_fzCtx) { fz_drop_context(g_fzCtx); g_fzCtx = NULL; }
    g_pageCount = 0;
    g_curPage = 0;
    g_zoom = 1.0;
    layer_free(&g_layer);
}

void RenderCurrentPage() {
    if (!g_fzDoc || g_curPage < 0 || g_curPage >= g_pageCount) return;
    if (g_hPageBmp) { DeleteObject(g_hPageBmp); g_hPageBmp = NULL; }

    fz_try(g_fzCtx) {
        fz_page *page = fz_load_page(g_fzCtx, g_fzDoc, g_curPage);
        fz_rect bounds = fz_page_bounds(g_fzCtx, page);
        fz_matrix ctm = fz_scale(g_zoom, g_zoom);
        
        g_pdfW = (int)(bounds.x1 - bounds.x0);
        g_pdfH = (int)(bounds.y1 - bounds.y0);
        g_imgW = (int)(g_pdfW * g_zoom);
        g_imgH = (int)(g_pdfH * g_zoom);

        BITMAPINFO bmi = {0};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = g_imgW;
        bmi.bmiHeader.biHeight = -g_imgH;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        
        void *bits = NULL;
        HDC hdc = GetDC(g_hMain);
        g_hPageBmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
        ReleaseDC(g_hMain, hdc);

        if (g_hPageBmp) {
            fz_pixmap *pixmap = fz_new_pixmap_with_bbox_and_data(
                g_fzCtx, fz_device_rgb(g_fzCtx), 
                fz_irect_from_rect(bounds), NULL, 1, g_imgW, bits);
            fz_clear_pixmap_with_value(g_fzCtx, pixmap, 0xFF);
            fz_run_page(g_fzCtx, page, fz_new_draw_device(g_fzCtx, NULL, pixmap), &ctm, NULL);
            fz_drop_pixmap(g_fzCtx, pixmap);
        }
        fz_drop_page(g_fzCtx, page);
    }
    fz_catch(g_fzCtx) {}

    wchar_t pageText[32];
    wsprintfW(pageText, L"%d/%d", g_curPage + 1, g_pageCount);
    SetWindowTextW(g_hEditPage, pageText);
    wchar_t zoomText[32];
    wsprintfW(zoomText, L"%d%%", (int)(g_zoom * 100));
    SetWindowTextW(g_hEditZoom, zoomText);
}

void RefreshBubbleList() {
    ListView_DeleteAllItems(g_hList);
    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        if (b->page != g_curPage + 1) continue;

        LVITEMW item = {0};
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        
        wchar_t buf[64];
        wsprintfW(buf, L"%d", b->seq ? b->seq : b->no);
        item.pszText = buf;
        ListView_InsertItem(g_hList, &item);

        wsprintfW(buf, L"%d", b->page);
        ListView_SetItemText(g_hList, i, 1, buf);

        wchar_t wText[BUB_TEXT_MAX];
        MultiByteToWideChar(CP_UTF8, 0, b->text, -1, wText, BUB_TEXT_MAX);
        ListView_SetItemText(g_hList, i, 2, wText);

        wsprintfW(buf, L"%.1f", b->x);
        ListView_SetItemText(g_hList, i, 3, buf);
    }
}

void ExportCSV() {
    if (g_layer.n == 0) return;
    
    // 1. 生成文件名
    wchar_t filePath[MAX_PATH];
    lstrcpynW(filePath, g_pdfPath, MAX_PATH);
    wchar_t *dot = wcsrchr(filePath, '.');
    if (dot) wcscpy(dot, L"_尺寸标注.csv");
    else wcscat(filePath, L"_尺寸标注.csv");

    // 2. 创建文件
    HANDLE hFile = CreateFileW(filePath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        MessageBoxW(g_hMain, L"无法创建CSV文件", L"错误", MB_ICONERROR);
        return;
    }

    // 3. 写入 UTF-8 BOM (防止Excel乱码)
    unsigned char bom[] = {0xEF, 0xBB, 0xBF};
    DWORD written;
    WriteFile(hFile, bom, 3, &written, NULL);

    // 4. 写入表头
    const char *header = "序号,页码,尺寸文本,X坐标,Y坐标\n";
    WriteFile(hFile, header, (DWORD)strlen(header), &written, NULL);

    // 5. 写入数据
    for (size_t i = 0; i < g_layer.n; i++) {
        Bubble *b = &g_layer.d[i];
        char line[256];
        // 注意：这里假设 Bubble 结构体里有 x, y, page, text, seq/no
        sprintf(line, "%d,%d,\"%s\",%.2f,%.2f\n", 
            b->seq ? b->seq : b->no, b->page, b->text, b->x, b->y);
        WriteFile(hFile, line, (DWORD)strlen(line), &written, NULL);
    }

    CloseHandle(hFile);
    
    // 6. 提示并打开
    wchar_t msg[256];
    wsprintfW(msg, L"导出成功！\n%s", filePath);
    MessageBoxW(g_hMain, msg, L"提示", MB_ICONINFORMATION);
    
    // 可选：自动打开文件
    // ShellExecuteW(g_hMain, L"open", filePath, NULL, NULL, SW_SHOWNORMAL);
}

/* 别忘了补上最后这个绘制函数，如果之前也截断了的话 */
void DrawBubbles(HDC hdc, int viewX, int viewY, int viewW, int viewH) {
    // 简单的绘制逻辑示例
    if (!g_hPageBmp) return;
    
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hOldBmp = (HBITMAP)SelectObject(hdcMem, g_hPageBmp);
    
    // 居中绘制
    int x = viewX + (viewW - g_imgW) / 2;
    int y = viewY + (viewH - g_imgH) / 2;
    
    StretchBlt(hdc, x, y, g_imgW, g_imgH, hdcMem, 0, 0, g_imgW, g_imgH, SRCCOPY);
    
    SelectObject(hdcMem, hOldBmp);
    DeleteDC(hdcMem);
}
