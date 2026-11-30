/* test 158: the boot intro (video + logo) inside ibara360.xex, gen/launcher/intro.bin (tools/launcher/mkintro.py).
 * The assembler finds the file by CMakeLists.txt's -Wa,-I. */
	.section .rodata
	.balign 16
	.globl intro_bin
	.type intro_bin, @object
intro_bin:
	.incbin "intro.bin"
	.size intro_bin, . - intro_bin
