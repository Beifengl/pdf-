# 编译器
CC = gcc

# 编译选项
# -O2: 优化级别
# -s: 剥离调试信息，减小体积
# -Imupdf/include: 引入 MuPDF 头文件路径
CFLAGS = -O2 -s -Imupdf/include

# 链接选项
# -static: 静态链接 GCC 运行时库，避免目标电脑缺少 dll
# -mwindows: 编译为 GUI 程序，不弹出黑框控制台
# -Lmupdf/lib: 引入 MuPDF 库文件路径
LDFLAGS = -static -mwindows -Lmupdf/lib

# 依赖库
# -lmupdf: MuPDF 库
# -lz: zlib (MuPDF 依赖)
# -lpthread: 多线程支持
# -lcomctl32 -lgdi32 -lcomdlg32 -luuid -lole32: Win32 API 依赖
LIBS = -lmupdf -lz -lpthread -lcomctl32 -lgdi32 -lcomdlg32 -luuid -lole32

# 目标可执行文件名
TARGET = PDF截转工具.exe

# 源文件
SRCS = src/main.c src/bubble.c src/pdf_extract.c

# 默认目标
all: $(TARGET)

# 编译链接规则
$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS) $(LIBS)

# 清理编译产物
clean:
	rm -f $(TARGET)

.PHONY: all clean
