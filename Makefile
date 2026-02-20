CC = gcc
CFLAGS = -Wall -Wextra -O2
TARGET = bool_gen

all: $(TARGET)

$(TARGET): bool_gen.c
	$(CC) $(CFLAGS) -o $(TARGET) bool_gen.c

run: $(TARGET)
	./$(TARGET) $(SEED)

pdf: $(TARGET)
	./$(TARGET) $(SEED) --pdf

clean:
	rm -f $(TARGET) variant_*.tex variant_*.pdf variant_*.aux variant_*.log

.PHONY: all run pdf clean
