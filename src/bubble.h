#ifndef BUBBLE_H
#define BUBBLE_H

#include <stddef.h>

#define BUB_TEXT_MAX 256

/* 单条尺寸标注气泡 */
typedef struct {
    int    no;          /* 自动编号（添加时递增，1-based） */
    int    seq;         /* 用户手动排序号（0=未设置） */
    int    page;        /* 所在页码（1-based） */
    double x, y;        /* PDF 坐标（点） */
    char   text[BUB_TEXT_MAX]; /* 尺寸文本，如 "Ø25 ±0.1" */
} Bubble;

/* 气泡图层 */
typedef struct {
    Bubble *d;
    size_t  n;
    size_t  cap;
} BubbleLayer;

void        layer_init(BubbleLayer *L);
void        layer_free(BubbleLayer *L);
Bubble     *layer_add(BubbleLayer *L, int page, double x, double y, const char *text);
BubbleLayer layer_filter_page(const BubbleLayer *L, int page);
void        layer_renumber(BubbleLayer *L);

#endif /* BUBBLE_H */
