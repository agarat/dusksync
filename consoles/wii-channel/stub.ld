/* The return code goes between the start of memory and its settings at 0x80002F00. Its variables go where the game was:
   the memory in between belongs to the system. */
OUTPUT_ARCH(powerpc:common)
ENTRY(_start)
SECTIONS
{
	. = 0x80001800;
	.init : { KEEP(*(.init)) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.* .sdata .sdata.* .sdata2 .sdata2.*) . = ALIGN(32); }
	ASSERT(. <= 0x80002F00, "the return code does not fit")
	. = 0x80004000;
	.bss : { __sbss_start = .; *(.sbss .sbss.* .bss .bss.* COMMON) . = ALIGN(32); __bss_end = .; }
	/DISCARD/ : { *(.eh_frame .comment .gnu.attributes .note*) }
}
