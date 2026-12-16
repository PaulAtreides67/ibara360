// Test 189: xam.xex ordinal 0x304 (xenia xam_table.inc), a copy of XamShowAchievementsUI.S's layout: L3 + R3 at true 240p
// opens the Guide (source/t240.c t240_tick). uint32_t XamShowGuideUI(uint32_t user_index); 0 = OK.

	.section .rodata.xsdk_imp_XamShowGuideUI, "a"
	.balign 4
	.globl	xsdk_imp_XamShowGuideUI
xsdk_imp_XamShowGuideUI:
	.long	0x00000304

	.section .text.xsdk_thunk_XamShowGuideUI, "ax"
	.balign 16
// The loader rewrites the first two words to load the export's address into r11.
	.globl	XamShowGuideUI
	.type	XamShowGuideUI, @function
XamShowGuideUI:
	.long	0x01000304
	.long	0x02000304
	mtctr	r11
	bctr
	.size	XamShowGuideUI, . - XamShowGuideUI

// elf2xex reads these records to build the import libraries header.
	.section .xsdk.imports, ""
	.long	xsdk_imp_XamShowGuideUI
	.long	XamShowGuideUI
	.long	0x304
	.long	0
	.ascii	"xam.xex\0\0\0\0\0\0\0\0\0"
