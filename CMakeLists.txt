cmake_minimum_required(VERSION 3.15)
project(pdf_app C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# 自动收集 src 下所有源文件
file(GLOB_RECURSE SOURCES "src/*.c")

# 查找 MuPDF
find_package(PkgConfig REQUIRED)
pkg_check_modules(MUPDF REQUIRED IMPORTED_TARGET libmupdf)

# 生成可执行文件
add_executable(${PROJECT_NAME} ${SOURCES})

# 头文件搜索路径
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# 链接 MuPDF 及 Windows 系统库
target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::MUPDF)

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        gdi32 comdlg32 gdiplus ws2_32 ole32 shell32
    )
endif()
