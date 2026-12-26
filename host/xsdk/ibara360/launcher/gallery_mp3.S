/* The gallery's music: the MPEG frames of 05.Endress_Train.mp3, unchanged and without the ID3 tags, compressed with
 * zlib by tools/launcher/mkmp3.py into gen/launcher/gallery_mp3.z. gallery_mp3.h has the sizes and the CRC;
 * launcher.c inflates it on its load thread. The assembler finds the file by CMakeLists.txt's -Wa,-I. */
	.section .rodata
	.balign 16
	.globl gallery_mp3_z
	.type gallery_mp3_z, @object
gallery_mp3_z:
	.incbin "gallery_mp3.z"
	.size gallery_mp3_z, . - gallery_mp3_z
