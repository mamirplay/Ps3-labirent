
.DEFAULT_GOAL := all

TARGET := labirent
TITLE := MAMIR Labirent
APPID := MAMIR0001
CONTENTID := UP0001-MAMIR0001_00-0000000000000000

include $(PSL1GHT)/ppu_rules

CFLAGS := -O2 -Wall $(MACHDEP) $(LIBPSL1GHT_INC)
LIBS := -lrsx -lgcm_sys -lio -lsysutil -lsysmodule -laudio -lpthread -lm -llv2

.PHONY: all pkg clean

all: $(TARGET).elf

$(TARGET).elf: main.c ; ppu-gcc $(CFLAGS) $< -o $@ $(LIBPSL1GHT_LIB) $(LIBS)

pkg: $(TARGET).pkg

clean: ; rm -rf build *.elf *.self *.pkg
