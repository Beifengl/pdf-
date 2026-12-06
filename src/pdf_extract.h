#ifndef PDF_EXTRACT_H
#define PDF_EXTRACT_H

#include "bubble.h"

/* 尺寸解析结果 */
typedef struct {
    double nominal;     /* 公称值 */
    double upper;       /* 上偏差 */
    double lower;       /* 下偏差 */
    int    is_diameter; /* 是否直径 */
    int    is_radius;   /* 是否半径 */
} DimRecord;

/* 从 PDF 文件中自动提取所有尺寸标注文本，写入图层
 * 返回提取到的数量 */
int pdf_extract_dimensions(const wchar_t *pdfPath, BubbleLayer *L);

/* 解析尺寸文本，如 "Ø25 ±0.1" "R12.5" "30 +0.05/-0.02"
 * 返回 1=成功解析，0=非尺寸文本 */
int dim_parse(const char *text, DimRecord *rec);

#endif /* PDF_EXTRACT_H */
