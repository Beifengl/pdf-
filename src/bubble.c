#include "bubble.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

void layer_init(BubbleLayer *L) {
    L->d   = NULL;
    L->n   = 0;
    L->cap = 0;
}

void layer_free(BubbleLayer *L) {
    free(L->d);
    L->d   = NULL;
    L->n   = 0;
    L->cap = 0;
}

static void layer_grow(BubbleLayer *L) {
    if (L->n >= L->cap) {
        size_t newCap = L->cap ? L->cap * 2 : 64;
        Bubble *p = (Bubble *)realloc(L->d, newCap * sizeof(Bubble));
        if (!p) return; /* 内存不足：保持原状，调用方需自行判定 */
        L->d   = p;
        L->cap = newCap;
    }
}

Bubble *layer_add(BubbleLayer *L, int page, double x, double y, const char *text) {
    layer_grow(L);
    if (L->n >= L->cap) return NULL; /* 扩容失败 */

    Bubble *b = &L->d[L->n++];
    b->no   = (int)L->n;
    b->seq  = 0;
    b->page = page;
    b->x    = x;
    b->y    = y;
    if (text) {
        strncpy(b->text, text, BUB_TEXT_MAX - 1);
    } else {
        b->text[0] = '\0';
    }
    b->text[BUB_TEXT_MAX - 1] = '\0';
    return b;
}

BubbleLayer layer_filter_page(const BubbleLayer *L, int page) {
    BubbleLayer out;
    layer_init(&out);
    for (size_t i = 0; i < L->n; i++) {
        if (L->d[i].page == page) {
            layer_add(&out, L->d[i].page, L->d[i].x, L->d[i].y, L->d[i].text);
        }
    }
    return out;
}

/* 排序比较：先按页码，再按 Y 坐标从上到下，最后按 X 从左到右 */
static int cmp_bubble(const void *a, const void *b) {
    const Bubble *ba = (const Bubble *)a;
    const Bubble *bb = (const Bubble *)b;

    if (ba->page != bb->page) return ba->page - bb->page;

    double dy = ba->y - bb->y;
    if (fabs(dy) > 5.0) return (dy < 0) ? -1 : 1;   /* Y 小的在上 */

    if (ba->x < bb->x) return -1;
    if (ba->x > bb->x) return  1;
    return 0;                                        /* 严格弱序 */
}

void layer_renumber(BubbleLayer *L) {
    if (L->n == 0) return;
    qsort(L->d, L->n, sizeof(Bubble), cmp_bubble);
    for (size_t i = 0; i < L->n; i++) {
        L->d[i].seq = (int)(i + 1);
    }
}
