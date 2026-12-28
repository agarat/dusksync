# make: builds app.elf, background.elf and app.smdh with devkitARM. ../build.sh packs the CIAs.
include $(DEVKITARM)/base_tools
export PATH := $(DEVKITPRO)/tools/bin:$(PATH)
VERSION ?= dev
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
PORTLIBS := $(DEVKITPRO)/portlibs/3ds
CFLAGS := -O2 -Wall -Wextra -Wno-unused-parameter $(ARCH) -mword-relocations -ffunction-sections -D__3DS__ -DVERSION='"$(VERSION)"' \
	-I../common -Ibuild -I$(DEVKITPRO)/libctru/include -I$(PORTLIBS)/include
COMMON := source/net.c $(addprefix ../common/,config.c text.c sync.c parse.c)

all: app.elf background.elf app.smdh

app.elf: source/main.c
background.elf: source/background.c
%.elf: $(COMMON) source/net.h $(wildcard ../common/*.h) build/ca_pem.o
	$(CC) $(CFLAGS) $(filter source/main.c source/background.c,$^) $(COMMON) build/ca_pem.o -specs=3dsx.specs $(ARCH) -Wl,--gc-sections \
		-L$(PORTLIBS)/lib -L$(DEVKITPRO)/libctru/lib -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm -o $@

build/ca_pem.o: ../common/ca.pem
	mkdir -p build
	bin2s -a 4 -H build/ca_pem.h $< > build/ca_pem.s
	$(CC) $(ARCH) -c build/ca_pem.s -o $@

app.smdh: icon.png
	smdhtool --create "Dusksync" "One save across your consoles" "agarat" $< $@

clean:
	rm -rf build app.elf background.elf app.smdh
