/* The launcher's boot intro (video and logo): gen/launcher/intro.bin, made by tools/launcher/mkintro.py.
 * The assembler finds the file by CMakeLists.txt's -Wa,-I. */
	.section .rodata
	.balign 16
	.globl intro_bin
	.type intro_bin, @object
intro_bin:
	.incbin "intro.bin"
	.size intro_bin, . - intro_bin
