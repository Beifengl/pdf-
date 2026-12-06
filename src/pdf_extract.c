#include "pdf_extract.h"
#include <mupdf/fitz.h>
#include <mupdf/pdf.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <wchar.h>
#include <ctype.h>

/* ===== 尺寸文本识别 ===== */

/* 判断字符是否为数字或小数点 */
static int is_num_char(char c) {
    return (c >= '0' && c <= '9') || c == '.';
}

/* 解析尺寸文本
 * 支持格式：
 *   Ø25  Ø25±0.1  Ø25 +0.1/-0.05
 *   R12.5  R12.5±0.2
 *   30  30±0.1  30 +0.05/-0.02
 *   45°  90°
 */
int dim_parse(const char *text, DimRecord *rec) {
    if (!text || !text[0]) return 0;

    memset(rec, 0, sizeof(DimRecord));

    const char *p = text;

    /* 跳过前导空格 */
    while (*p == ' ') p++;

    /* 检测直径符号 Ø (UTF-8: C3 98) 或 半径 R */
    if ((unsigned char)p[0] == 0xC3 && (unsigned char)p[1] == 0x98) {
        rec->is_diameter = 1;
        p += 2;
    } else if (toupper(*p) == 'R' && is_num_char(p[1])) {
        rec->is_radius = 1;
        p++;
    }

    /* 解析公称值 */
    char numBuf[32];
    int ni = 0;
    while (is_num_char(*p) && ni < 31) {
        numBuf[ni++] = *p++;
    }
    numBuf[ni] = '\0';
    if (ni == 0) return 0;
    rec->nominal = atof(numBuf);

    /* 跳过空格 */
    while (*p == ' ') p++;

    /* 检测 ± 符号 (UTF-8: C2 B1) */
    if ((unsigned char)p[0] == 0xC2 && (unsigned char)p[1] == 0xB1) {
        p += 2;
        while (*p == ' ') p++;
        ni = 0;
        while (is_num_char(*p) && ni < 31) {
            numBuf[ni++] = *p++;
        }
        numBuf[ni] = '\0';
        if (ni > 0) {
            rec->upper = atof(numBuf);
            rec->lower = -rec->upper;
        }
        return 1;
    }

    /* 检测 +x/-y 格式 */
    if (*p == '+') {
        p++;
        ni = 0;
        while (is_num_char(*p) && ni < 31) {
            numBuf[ni++] = *p++;
        }
        numBuf[ni] = '\0';
        if (ni > 0) rec->upper = atof(numBuf);

        while (*p == ' ') p++;
        if (*p == '/') p++;
        if (*p == '-') p++;
        ni = 0;
        while (is_num_char(*p) && ni < 31) {
            numBuf[ni++] = *p++;
        }
        numBuf[ni] = '\0';
        if (ni > 0) rec->lower = -atof(numBuf);
        return 1;
    }

    /* 检测度数符号 ° (UTF-8: C2 B0) */
    if ((unsigned char)p[0] == 0xC2 && (unsigned char)p[1] == 0xB0) {
        return 1;
    }

    /* 纯数字也算有效尺寸 */
    return (rec->nominal > 0) ? 1 : 0;
}

/* ===== 判断文本是否为尺寸标注 ===== */
static int is_dimension_text(const char *text) {
    DimRecord rec;
    return dim_parse(text, &rec);
}

/* ===== MuPDF 文本提取回调 ===== */

/* 用于收集文本 span 的上下文 */
typedef struct {
    fz_context *ctx;
    BubbleLayer *layer;
    int curPage;  /* 1-based */
} ExtractCtx;

/* 文本设备回调：处理每个文本 span */
static void extract_span(fz_context *ctx, void *user,
    const fz_matrix *ctm, const char *text,
    fz_font *font, float size, int wmode,
    const float *bbox, const int *char_codes,
    const int *char_count, const float *char_x,
    const float *char_y, int flags)
{
    ExtractCtx *ec = (ExtractCtx *)user;
    if (!text || !text[0]) return;

    /* 计算文本中心坐标（PDF坐标） */
    double cx = (bbox[0] + bbox[2]) / 2.0;
    double cy = (bbox[1] + bbox[3]) / 2.0;

    /* 通过 CTM 变换到页面坐标 */
    fz_point pt = { cx, cy };
    fz_transform_point(&pt, ctm);

    /* 检查是否为尺寸标注 */
    if (is_dimension_text(text)) {
        layer_add(ec->layer, ec->curPage, pt.x, pt.y, text);
    }
}

/* ===== 主提取函数 ===== */
int pdf_extract_dimensions(const wchar_t *pdfPath, BubbleLayer *L) {
    fz_context *ctx = NULL;
    fz_document *doc = NULL;
    int totalFound = 0;

    /* 宽字符路径转 UTF-8 */
    char pathUtf8[MAX_PATH * 4];
    WideCharToMultiByte(CP_UTF8, 0, pdfPath, -1, pathUtf8, sizeof(pathUtf8), NULL, NULL);

    ctx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!ctx) return 0;

    fz_try(ctx) {
        doc = fz_open_document(ctx, pathUtf8);
        int pageCount = fz_count_pages(ctx, doc);

        for (int pg = 0; pg < pageCount; pg++) {
            fz_page *page = fz_load_page(ctx, doc, pg);
            fz_rect bounds = fz_page_bounds(ctx, page);

            ExtractCtx ec = { ctx, L, pg + 1 };

            /* 创建文本设备 */
            fz_stext_device *dev = fz_new_stext_device(ctx, NULL, NULL, NULL);

            /* 使用 run_page 配合文本设备提取 */
            fz_run_page_contents(ctx, page, (fz_device *)dev, &fz_identity, NULL);

            /* 遍历 stext 结构提取文本 */
            fz_stext_sheet *sheet = dev->sheet;
            if (sheet) {
                for (fz_stext_block *blk = sheet->first_block; blk; blk = blk->next) {
                    if (blk->type != FZ_STEXT_BLOCK_TEXT) continue;

                    for (fz_stext_line *line = blk->first_line; line; line = line->next) {
                        for (fz_stext_span *span = line->first_span; span; span = span->next) {
                            if (!span->text[0]) continue;

                            /* 计算 span 中心坐标 */
                            double cx = (span->bbox.x0 + span->bbox.x1) / 2.0;
                            double cy = (span->bbox.y0 + span->bbox.y1) / 2.0;

                            if (is_dimension_text(span->text)) {
                                layer_add(L, pg + 1, cx, cy, span->text);
                                totalFound++;
                            }
                        }
                    }
                }
            }

            fz_drop_device(ctx, (fz_device *)dev);
            fz_drop_page(ctx, page);
        }

        fz_drop_document(ctx, doc);
    }
    fz_catch(ctx) {
        /* 静默处理错误 */
    }

    fz_drop_context(ctx);
    return totalFound;
}
