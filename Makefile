# ==========================================
# PDF截转工具 - Makefile for MSYS2/MinGW64
# ==========================================

# 1. 编译器设置
CC = gcc

# 2. 目标程序名称
TARGET = PDF截转工具.exe

# 3. 源文件与目标文件
# 确保 src 目录下有这三个文件
SRCS = src/main.c src/pdf_extract.c src/bubble.c
OBJS = $(SRCS:.c=.o)

# 4. 编译选项 (CFLAGS)
# -Wall: 显示所有警告
# -O2: 优化代码
# -I/mingw64/include: 告诉编译器去 MSYS2 的 include 目录找 mupdf/fitz.h
CFLAGS = -Wall -O2 -I/mingw64/include

# 5. 链接选项 (LDFLAGS & LIBS)
# -L/mingw64/lib: 告诉编译器去 MSYS2 的 lib 目录找库文件
LDFLAGS = -L/mingw64/lib

# 链接的库列表：
# -lmupdf: MuPDF 核心库
# -lmupdf-third: MuPDF 第三方依赖 (如 freetype, openjpeg 等)
# -lgdi32 -lcomdlg32 -lwindowscodecs: Windows 图形界面和对话框所需的系统库
# -lcomctl32: 通用控件库 (用于 ListView, StatusBar 等)
LIBS = -lmupdf -lmupdf-third -lgdi32 -lcomdlg32 -lwindowscodecs -lcomctl32

# ==========================================
# 编译规则
# ==========================================

# 默认目标
all: $(TARGET)

# 链接生成可执行文件
$(TARGET): $(OBJS)
	@echo "正在链接生成 $(TARGET)..."
	$(CC) $(OBJS) -o $@ $(LDFLAGS) $(LIBS)
	@echo "编译完成！"

# 编译源文件生成 .o 目标文件
# -MMD -MP: 自动生成头文件依赖关系，修改头文件时会自动重新编译
%.o: %.c
	@echo "正在编译 $<..."
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# 清理编译生成的中间文件和可执行文件
clean:
	@echo "正在清理..."
	rm -f $(OBJS) $(TARGET)
	rm -f src/*.d

# 引入自动生成的头文件依赖文件 (.d)
-include $(OBJS:.o=.d)

.PHONY: all clean
