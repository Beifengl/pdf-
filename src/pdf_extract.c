#include "pdf_extract.h"
#include <mupdf/fitz.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <ctype.h>

/* ===== 尺寸文本识别 ===== */

static int is_num_char(char c) {
    return (c >= '0' && c <= '9') || c == '.';
}

/* 解析尺寸文本，返回 1=是尺寸，0=不是 */
int dim_parse(const char *text, DimRecord *rec) {
    if (!text || !text[0]) return 0;

    memset(rec, 0, sizeof(DimRecord));

    const unsigned char *p = (const unsigned char *)text;
    while (*p == ' ') p++;

    /* Ø (UTF-8: C3 98) */
    if (p[0] == 0xC3 && p[1] == 0x98) {
        rec->is_diameter = 1;
        p += 2;
    } else if (toupper(*p) == 'R' && is_num_char((char)p[1])) {
        rec->is_radius = 1;
        p++;
    }

    /* 公称值 */
    char numBuf[32];
    int ni = 0;
    while (is_num_char((char)*p) && ni < 31) numBuf[ni++] = (char)*p++;
    numBuf[ni] = '\0';
    if (ni == 0) return 0;
    rec->nominal = atof(numBuf);

    while (*p == ' ') p++;

    /* ± (UTF-8: C2 B1) */
    if (p[0] == 0xC2 && p[1] == 0xB1) {
        p += 2;
        while (*p == ' ') p++;
        ni = 0;
        while (is_num_char((char)*p) && ni < 31) numBuf[ni++] = (char)*p++;
        numBuf[ni] = '\0';
        if (ni > 0) {
            rec->upper = atof(numBuf);
            rec->lower = -rec->upper;
        }
        return 1;
    }

    /* +x/-y */
    if (*p == '+') {
        p++;
        ni = 0;
        while (is_num_char((char)*p) && ni < 31) numBuf[ni++] = (char)*p++;
        numBuf[ni] = '\0';
        if (ni > 0) rec->upper = atof(numBuf);

        while (*p == ' ') p++;
        if (*p == '/') p++;
        if (*p == '-') p++;
        ni = 0;
        while (is_num_char((char)*p) && ni < 31) numBuf[ni++] = (char)*p++;
        numBuf[ni] = '\0';
        if (ni > 0) rec->lower = -atof(numBuf);
        return 1;
    }

    /* ° (UTF-8: C2 B0) */
    if (p[0] == 0xC2 && p[1] == 0xB0) return 1;

    return (rec->nominal > 0) ? 1 : 0;
}

static int is_dimension_text(const char *text) {
    DimRecord rec;
    return dim_parse(text, &rec);
}

/* ===== 主提取函数（MuPDF 1.24+ 新 API） ===== */
int pdf_extract_dimensions(const wchar_t *pdfPath, BubbleLayer *L) {
    if (!pdfPath || !L) return 0;

    fz_context *ctx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!ctx) return 0;

    int total = 0;
    char pathUtf8[2048] = {0};
    if (!WideCharToMultiByte(CP_UTF8, 0, pdfPath, -1,
                             pathUtf8, (int)sizeof(pathUtf8), NULL, NULL)) {
        fz_drop_context(ctx);
        return 0;
    }

    fz_try(ctx) {
        fz_document *doc = fz_open_document(ctx, pathUtf8);
        int pageCount = fz_count_pages(ctx, doc);

        for (int pg = 0; pg < pageCount; pg++) {
            fz_page *page = fz_load_page(ctx, doc, pg);
            fz_rect bounds = fz_bound_page(ctx, page);

            fz_stext_options opts = {0};
            fz_stext_page *tp = fz_new_stext_page(ctx, bounds);
            fz_device *dev = fz_new_stext_device(ctx, tp, &opts);

            fz_run_page(ctx, page, dev, fz_identity, NULL);
            fz_close_device(ctx, dev);
            fz_drop_device(ctx, dev);

            for (fz_stext_block *blk = tp->first_block; blk; blk = blk->next) {
                if (blk->type != FZ_STEXT_BLOCK_TEXT) continue;
                for (fz_stext_line *line = blk->first_line; line; line = line->next) {
                    for (fz_stext_span *span = line->first_span; span; span = span->next) {
                        if (!span->text || !span->text[0]) continue;
                        double cx = (span->bbox.x0 + span->bbox.x1) / 2.0;
                        double cy = (span->bbox.y0 + span->bbox.y1) / 2.0;
                        if (is_dimension_text(span->text)) {
                            layer_add(L, pg + 1, cx, cy, span->text);
                            total++;
                        }
                    }
                }
            }

            fz_drop_stext_page(ctx, tp);
            fz_drop_page(ctx, page);
        }

        fz_drop_document(ctx, doc);
    }
    fz_catch(ctx) {
        /* 静默：逐页容错，保持已提取结果 */
    }

    fz_drop_context(ctx);
    return total;
}
