# make: builds boot.dol with devkitPPC. MBEDTLS is the folder made by common/get-mbedtls.sh.
include $(DEVKITPPC)/wii_rules

MBEDTLS ?= ../../build/mbedtls
VERSION ?= dev
# The app loads high in memory so that Nintendont can be copied below it before the jump.
LOAD_ADDR := 0x81200000
FLAGS := -O2 $(MACHDEP) -ffunction-sections -fdata-sections -I$(MBEDTLS)/include -I../common -Ibuild -I$(LIBOGC_INC) \
	-DMBEDTLS_USER_CONFIG_FILE='"tls_config.h"'
CFLAGS := $(FLAGS) -Wall -Wextra -Wno-unused-parameter -DHTTP_TLS -DLOAD_ADDR=$(LOAD_ADDR)u -DVERSION='"$(VERSION)"'
SOURCES := $(wildcard source/*.c) $(addprefix ../common/,config.c text.c sync.c parse.c http.c tls.c)
LIBRARY := $(patsubst $(MBEDTLS)/library/%.c,build/mbedtls/%.o,$(wildcard $(MBEDTLS)/library/*.c))

boot.dol: boot.elf
	elf2dol $< $@

boot.elf: $(SOURCES) $(wildcard source/*.h ../common/*.h) build/ca_pem.o build/music.o $(LIBRARY)
	$(CC) $(CFLAGS) $(SOURCES) build/ca_pem.o build/music.o $(LIBRARY) $(MACHDEP) -Wl,--gc-sections,--section-start,.init=$(LOAD_ADDR) \
		-L$(LIBOGC_LIB) -lasnd -lwiiuse -lbte -lfat -logc -lm -o $@

build/ca_pem.o: ../common/ca.pem
	mkdir -p build
	(cat $<; printf '\0') > build/ca.pem
	bin2s -a 4 -H build/ca_pem.h build/ca.pem > build/ca_pem.s
	$(CC) $(MACHDEP) -c build/ca_pem.s -o $@

build/music.o: music.wav
	mkdir -p build
	tail -c +45 $< > build/music.pcm # without the header of the .wav
	bin2s -a 32 -H build/music_pcm.h build/music.pcm > build/music.s
	$(CC) $(MACHDEP) -c build/music.s -o $@

build/mbedtls/%.o: $(MBEDTLS)/library/%.c ../common/tls_config.h
	mkdir -p build/mbedtls
	$(CC) $(FLAGS) -w -c $< -o $@

clean:
	rm -rf build boot.elf boot.dol
