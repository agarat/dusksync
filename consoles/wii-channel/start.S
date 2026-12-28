/* The Wii starts a channel here, at 0x3400, with address translation off. libogc's own start code sets up the
   processor and expects either mode, so this only goes to it. */
	.section .init
	.globl _start
_start:
	lis 3, FORWARDER@h
	ori 3, 3, FORWARDER@l
	clrlwi 3, 3, 2
	mtctr 3
	bctr
