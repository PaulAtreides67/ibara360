// Test 189: xam.xex ordinal 0x2EA (xenia xam_table.inc), a copy of XamShowAchievementsUI.S's layout: the diagnostic in
// source/t240.c t240_tick. uint32_t XamIsSysUiInvokedByXenonButton(void);

	.section .rodata.xsdk_imp_XamIsSysUiInvokedByXenonButton, "a"
	.balign 4
	.globl	xsdk_imp_XamIsSysUiInvokedByXenonButton
xsdk_imp_XamIsSysUiInvokedByXenonButton:
	.long	0x000002ea

	.section .text.xsdk_thunk_XamIsSysUiInvokedByXenonButton, "ax"
	.balign 16
// The loader rewrites the first two words to load the export's address into r11.
	.globl	XamIsSysUiInvokedByXenonButton
	.type	XamIsSysUiInvokedByXenonButton, @function
XamIsSysUiInvokedByXenonButton:
	.long	0x010002ea
	.long	0x020002ea
	mtctr	r11
	bctr
	.size	XamIsSysUiInvokedByXenonButton, . - XamIsSysUiInvokedByXenonButton

// elf2xex reads these records to build the import libraries header.
	.section .xsdk.imports, ""
	.long	xsdk_imp_XamIsSysUiInvokedByXenonButton
	.long	XamIsSysUiInvokedByXenonButton
	.long	0x2ea
	.long	0
	.ascii	"xam.xex\0\0\0\0\0\0\0\0\0"
