# make: builds app.elf, background.elf and app.smdh with devkitARM. ../build.sh packs the CIAs.
include $(DEVKITARM)/base_tools
export PATH := $(DEVKITPRO)/tools/bin:$(PATH)
VERSION ?= dev
TITLE_VERSION ?= 0
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
PORTLIBS := $(DEVKITPRO)/portlibs/3ds
CFLAGS := -O2 -Wall -Wextra -Wno-unused-parameter $(ARCH) -mword-relocations -ffunction-sections -D__3DS__ -DVERSION='"$(VERSION)"' -DTITLE_VERSION=$(TITLE_VERSION) \
	-I../common -Ibuild -I$(DEVKITPRO)/libctru/include -I$(PORTLIBS)/include
COMMON := source/net.c $(addprefix ../common/,config.c text.c sync.c parse.c)

all: app.elf background.elf app.smdh

APP := source/layout.c ../common/ui.c ../common/screen.c

app.elf: source/main.c $(APP) build/ui_data.o
background.elf: source/background.c
%.elf: $(COMMON) source/net.h $(wildcard ../common/*.h) build/ca_pem.o
	$(CC) $(CFLAGS) $(filter-out $(COMMON) %.h,$^) $(COMMON) -specs=3dsx.specs $(ARCH) -Wl,--gc-sections \
		-L$(PORTLIBS)/lib -L$(DEVKITPRO)/libctru/lib -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm -o $@

build/ca_pem.o: ../common/ca.pem
	mkdir -p build
	bin2s -a 4 -H build/ca_pem.h $< > build/ca_pem.s
	$(CC) $(ARCH) -c build/ca_pem.s -o $@

build/ui_data.o: $(wildcard ui/*)
	mkdir -p build
	bin2s -a 4 -H build/ui_data.h $^ > build/ui_data.s
	$(CC) $(ARCH) -c build/ui_data.s -o $@

app.smdh: icon.png
	smdhtool --create "Dusksync" "One save across your consoles" "agarat" $< $@

clean:
	rm -rf build app.elf background.elf app.smdh
