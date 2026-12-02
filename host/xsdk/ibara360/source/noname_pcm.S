/* test 167: Black Label's NO NAME (seq 0) = the remix "Weapon Select" as an embedded PS2 stream
 * (gen/ibarablk/noname.pcm, tools/noname/mknoname.py). ibarablk.xex only. */
	.section .rodata
	.balign 16
	.globl noname_pcm
	.type noname_pcm, @object
noname_pcm:
	.incbin "noname.pcm"
	.globl noname_pcm_end
	.type noname_pcm_end, @object
noname_pcm_end:
	.size noname_pcm, . - noname_pcm
