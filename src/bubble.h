#ifndef BUBBLE_H
#define BUBBLE_H

#include <stddef.h>

#define BUB_TEXT_MAX 256

/* 单条尺寸标注气泡 */
typedef struct {
    int    no;          /* 自动编号 */
    int    seq;         /* 用户手动排序号（0=未设置） */
    int    page;        /* 所在页码（1-based） */
    double x, y;        /* PDF 坐标（点） */
    char   text[BUB_TEXT_MAX]; /* 尺寸文本，如 "Ø25 ±0.1" */
} Bubble;

/* 气泡图层 */
typedef struct {
    Bubble *d;          /* 动态数组 */
    size_t  n;          /* 当前数量 */
    size_t  cap;        /* 容量 */
} BubbleLayer;

/* 初始化图层 */
void layer_init(BubbleLayer *L);

/* 释放图层内存 */
void layer_free(BubbleLayer *L);

/* 添加一条气泡，返回指针 */
Bubble *layer_add(BubbleLayer *L, int page, double x, double y, const char *text);

/* 按页码筛选，返回新图层（调用者负责 layer_free） */
BubbleLayer layer_filter_page(const BubbleLayer *L, int page);

/* 重新编号（按页码+Y坐标排序后重编 seq） */
void layer_renumber(BubbleLayer *L);

#endif /* BUBBLE_H */
