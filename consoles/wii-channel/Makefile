# make: builds channel.dol with devkitPPC. pack.py turns it into the .wad
include $(DEVKITPPC)/wii_rules

# Above the app, which has to fit below: dolboot checks it.
LOAD_ADDR := 0x80B00000
FLAGS := -Os $(MACHDEP) -Wall -I$(LIBOGC_INC) -Ibuild

channel.dol: build/launcher.dol build/start.bin join.py
	python3 join.py build/start.bin build/launcher.dol $@

build/launcher.dol: build/launcher.elf
	elf2dol $< $@

build/launcher.elf: main.c ../wii/source/dolboot.c ../wii/source/channel.h build/stub_bin.o
	$(CC) $(FLAGS) -DLOAD_ADDR=$(LOAD_ADDR)u main.c ../wii/source/dolboot.c build/stub_bin.o $(MACHDEP) \
		-Wl,--section-start,.init=$(LOAD_ADDR) -L$(LIBOGC_LIB) -lfat -logc -lm -o $@

build/start.bin: start.S
	mkdir -p build
	$(CC) $(MACHDEP) -DFORWARDER=$(LOAD_ADDR) -nostdlib -Wl,-Ttext-segment=0x80003400 $< -o build/start.elf
	$(OBJCOPY) -O binary build/start.elf $@

STUB_FLAGS := -mrvl -mcpu=750 -meabi -mhard-float -msdata=none -O2 -w -ffunction-sections -fdata-sections -I$(LIBOGC_INC)
STUB_OBJECTS := $(patsubst stub/%,build/%.o,$(wildcard stub/*.S stub/*.c))

build/%.S.o: stub/%.S
	mkdir -p build
	$(CC) $(STUB_FLAGS) -D_LANGUAGE_ASSEMBLY -DHW_RVL -c $< -o $@

build/%.c.o: stub/%.c config.h
	mkdir -p build
	$(CC) $(STUB_FLAGS) -c $< -o $@

build/stub_bin.o: $(STUB_OBJECTS) stub.ld
	$(CC) $(STUB_FLAGS) -nostdlib -Wl,--gc-sections -T stub.ld $(STUB_OBJECTS) -o build/stub.elf
	$(OBJCOPY) -O binary build/stub.elf build/stub.bin
	bin2s -a 32 -H build/stub_bin.h build/stub.bin > build/stub_bin.s
	$(CC) $(MACHDEP) -c build/stub_bin.s -o $@

clean:
	rm -rf build channel.dol
