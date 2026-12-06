cmake_minimum_required(VERSION 3.20)
project(PdfBubbleTool C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# vcpkg 的 libmupdf 在 Windows 只提供静态 triplet，必须先 find 再链接
find_package(unofficial-libmupdf CONFIG REQUIRED)

add_executable(PdfBubbleTool WIN32
    src/main.c
    src/bubble.c
    src/bubble.h
    src/pdf_extract.c
    src/pdf_extract.h
)

target_include_directories(PdfBubbleTool PRIVATE src)

target_link_libraries(PdfBubbleTool PRIVATE
    unofficial::libmupdf::libmupdf
    comctl32 comdlg32 shell32
)

target_compile_definitions(PdfBubbleTool PRIVATE
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

if (MSVC)
    target_compile_options(PdfBubbleTool PRIVATE /W3 /utf-8)
endif()
