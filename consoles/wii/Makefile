# make: builds boot.dol with devkitPPC. MBEDTLS is the folder made by common/get-mbedtls.sh.
include $(DEVKITPPC)/wii_rules

MBEDTLS ?= ../../build/mbedtls
VERSION ?= dev
# The app loads above the 8 MB where Nintendont is copied before the jump. See wii_fits in build.sh for the upper limit.
LOAD_ADDR := 0x80800000
FLAGS := -O2 $(MACHDEP) -ffunction-sections -fdata-sections -I$(MBEDTLS)/include -I../common -Ibuild -I$(LIBOGC_INC) -I$(PORTLIBS_PATH)/ppc/include \
	-DMBEDTLS_USER_CONFIG_FILE='"tls_config.h"'
CFLAGS := $(FLAGS) -Wall -Wextra -Wno-unused-parameter -DHTTP_TLS -DLOAD_ADDR=$(LOAD_ADDR)u -DVERSION='"$(VERSION)"'
SOURCES := $(wildcard source/*.c) $(addprefix ../common/,config.c text.c sync.c parse.c http.c card.c tls.c ui.c screen.c)
LIBRARY := $(patsubst $(MBEDTLS)/library/%.c,build/mbedtls/%.o,$(wildcard $(MBEDTLS)/library/*.c))

boot.dol: boot.elf
	elf2dol $< $@

boot.elf: $(SOURCES) $(wildcard source/*.h ../common/*.h) build/ca_pem.o build/ui_data.o $(LIBRARY)
	$(CC) $(CFLAGS) $(SOURCES) build/ca_pem.o build/ui_data.o $(LIBRARY) $(MACHDEP) -Wl,--gc-sections,--section-start,.init=$(LOAD_ADDR) \
		-L$(LIBOGC_LIB) -L$(PORTLIBS_PATH)/ppc/lib -lz -lwiiuse -lbte -lfat -logc -lm -o $@

build/ca_pem.o: ../common/ca.pem
	mkdir -p build
	(cat $<; printf '\0') > build/ca.pem
	bin2s -a 4 -H build/ca_pem.h build/ca.pem > build/ca_pem.s
	$(CC) $(MACHDEP) -c build/ca_pem.s -o $@

build/ui_data.o: $(wildcard ui/*)
	mkdir -p build
	bin2s -a 4 -H build/ui_data.h $^ > build/ui_data.s
	$(CC) $(MACHDEP) -c build/ui_data.s -o $@

build/mbedtls/%.o: $(MBEDTLS)/library/%.c ../common/tls_config.h
	mkdir -p build/mbedtls
	$(CC) $(FLAGS) -w -c $< -o $@

clean:
	rm -rf build boot.elf boot.dol
