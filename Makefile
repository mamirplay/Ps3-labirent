
TARGET = labirent
SOURCES = main.c

CC = gcc
CFLAGS = -Wall -O2

all:
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)

clean:
	rm -f $(TARGET)
