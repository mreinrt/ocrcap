# Compiler
CC = gcc

# Compiler flags
CFLAGS = $(shell pkg-config --cflags gtk+-3.0 lept tesseract) -O2 -Wall

# Linker flags
LIBS = $(shell pkg-config --libs gtk+-3.0 lept tesseract) -lm

# Target executable
TARGET = ocrcap

# Source files
SRC = main.c

# Default build
all: $(TARGET)

# Build the target
$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)

# Clean build artifacts
clean:
	rm -f $(TARGET)

# Optional installation
install: $(TARGET)
	install -Dm755 $(TARGET) /usr/local/bin/$(TARGET)

.PHONY: all clean install
