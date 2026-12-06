#include "pdf_extract.h"
#include <mupdf/fitz.h>
#include <windows.h>          /* WideCharToMultiByte, CP_UTF8 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <ctype.h>

/* ===== 尺寸文本识别 ===== */

static int is_num_char(char c) {
    return (c >= '0' && c <= '9') || c == '.';
}

int dim_parse(const char *text, DimRecord *rec) {
    if (!text || !text[0]) return 0;

    memset(rec, 0, sizeof(DimRecord));

    const unsigned char *p = (const unsigned char *)text;
    while (*p == ' ') p++;

    /* Ø (UTF-8: C3 98) */
    if (p[0] == 0xC3 && p[1] == 0x98) {
        rec->is_diameter = 1;
        p += 2;
    } else if (toupper((unsigned char)*p) == 'R' && is_num_char((char)p[1])) {
        rec->is_radius = 1;
        p++;
    }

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

/* ===== MuPDF 1.26: 从 fz_stext_line 拼接 UTF-8 文本 =====
 * 1.26 移除了 fz_stext_span，字符改为 fz_stext_char 链表。
 * 间距 > size*1.2 时补一个空格，避免 "Ø25±0.1" 被压成一体。
 */
static void line_get_text(fz_stext_line *line, char *out, size_t outsz) {
    if (!out || outsz == 0) return;
    out[0] = '\0';

    size_t oi = 0;
    fz_stext_char *ch = line->first_char;
    fz_point prev = {0, 0};
    int first = 1;

    while (ch) {
        if (!first) {
            float gap = ch->origin.x - prev.x;
            float sz  = (ch->size > 0) ? ch->size : 10.0f;
            if (gap > sz * 1.2f) {
                if (oi + 1 < outsz) out[oi++] = ' ';
            }
        }

        unsigned int c = (unsigned int)ch->c;

        if (c < 0x80) {
            if (oi + 1 < outsz) out[oi++] = (char)c;
        } else if (c < 0x800) {
            if (oi + 2 < outsz) {
                out[oi++] = (char)(0xC0 | (c >> 6));
                out[oi++] = (char)(0x80 | (c & 0x3F));
            }
        } else if (c < 0x10000) {
            if (oi + 3 < outsz) {
                out[oi++] = (char)(0xE0 | (c >> 12));
                out[oi++] = (char)(0x80 | ((c >> 6) & 0x3F));
                out[oi++] = (char)(0x80 | (c & 0x3F));
            }
        } else {
            if (oi + 4 < outsz) {
                out[oi++] = (char)(0xF0 | (c >> 18));
                out[oi++] = (char)(0x80 | ((c >> 12) & 0x3F));
                out[oi++] = (char)(0x80 | ((c >> 6) & 0x3F));
                out[oi++] = (char)(0x80 | (c & 0x3F));
            }
        }

        prev = ch->origin;
        first = 0;
        ch = ch->next;
    }

    out[oi] = '\0';
}

/* ===== 主提取函数（MuPDF 1.26 API） ===== */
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

                /* 1.26: first_line 位于 union u.t 中 */
                for (fz_stext_line *line = blk->u.t.first_line; line; line = line->next) {
                    char text[1024];
                    line_get_text(line, text, sizeof(text));
                    if (!text[0]) continue;

                    /* 用 line 的 bbox 中心作为气泡位置 */
                    double cx = (line->bbox.x0 + line->bbox.x1) / 2.0;
                    double cy = (line->bbox.y0 + line->bbox.y1) / 2.0;

                    if (is_dimension_text(text)) {
                        layer_add(L, pg + 1, cx, cy, text);
                        total++;
                    }
                }
            }

            fz_drop_stext_page(ctx, tp);
            fz_drop_page(ctx, page);
        }

        fz_drop_document(ctx, doc);
    }
    fz_catch(ctx) {
        /* 逐页容错，保留已提取结果 */
    }

    fz_drop_context(ctx);
    return total;
    }
