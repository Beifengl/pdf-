# PDF截转工具 (PdfBubbleTool)

将矢量 PDF 图纸中的尺寸标注自动提取为带序号的"气泡"，在页面上叠加显示，并支持导出 CSV。

## 功能

- 打开 PDF、翻页、缩放、适应窗口
- 一键从矢量文本中提取尺寸标注（识别 `Ø`、`R`、`±`、`+x/-y`、`°`）
- 按「页 → Y → X」自动排序编号，可在列表中查看
- 页面叠加红色序号气泡
- 导出 UTF-8 BOM CSV（Excel 直接打开不乱码）

## 目录结构

```
.
├── .github/workflows/build.yml
├── CMakeLists.txt
├── vcpkg.json
├── README.md
└── src/
    ├── bubble.c / bubble.h            图层与排序
    ├── pdf_extract.c / pdf_extract.h  MuPDF 尺寸文本提取
    └── main.c                         Win32 UI 与渲染
```

## 本地构建（Windows）

前置：Visual Studio 2022（含 C++ 桌面开发）、CMake ≥ 3.20、vcpkg。

```powershell
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat

cmake -B build -S . `
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static `
  -DCMAKE_BUILD_TYPE=Release

cmake --build build --config Release
```

产物：`build/Release/PdfBubbleTool.exe`

## GitHub Actions

推送到 `main` / `master` 后自动构建，`PdfBubbleTool-win-x64` 产物可在 Actions 页面的 Artifacts 下载。

## 已知限制

- 当前对每个 stext span 独立判定；跨 span 拆分的尺寸（如 "Ø25" 与 "±0.1" 被分成两段）不会合并。如需合并，可在 `pdf_extract.c` 中按 line 聚合后再判定。
- 页面显示不支持拖动滚动，视图按窗口大小居中；后续可加滚动条与 `g_scrollX/Y`。
