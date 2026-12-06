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
        L->cap = L->cap ? L->cap * 2 : 64;
        L->d = (Bubble *)realloc(L->d, L->cap * sizeof(Bubble));
    }
}

Bubble *layer_add(BubbleLayer *L, int page, double x, double y, const char *text) {
    layer_grow(L);
    Bubble *b = &L->d[L->n++];
    b->no   = (int)L->n;
    b->seq  = 0;
    b->page = page;
    b->x    = x;
    b->y    = y;
    strncpy(b->text, text, BUB_TEXT_MAX - 1);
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

/* 排序比较：先按页码，再按Y坐标从上到下，最后按X坐标从左到右 */
static int cmp_bubble(const void *a, const void *b) {
    const Bubble *ba = (const Bubble *)a;
    const Bubble *bb = (const Bubble *)b;
    if (ba->page != bb->page) return ba->page - bb->page;
    /* Y坐标差超过5点视为不同行 */
    double dy = ba->y - bb->y;
    if (fabs(dy) > 5.0) return (dy < 0) ? -1 : 1;  /* Y小的在上 */
    return (ba->x < bb->x) ? -1 : 1;
}

void layer_renumber(BubbleLayer *L) {
    if (L->n == 0) return;
    qsort(L->d, L->n, sizeof(Bubble), cmp_bubble);
    for (size_t i = 0; i < L->n; i++) {
        L->d[i].seq = (int)(i + 1);
    }
}
