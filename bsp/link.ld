/*
 * Linker script for bare-metal programs on RISC-V VP++ linux*-vp.
 * The VP loads the ELF to its physical addresses and starts all harts at _start.
 * RAM: 1 GiB (linux32) / 2 GiB (linux64); we use the first 512 MiB.
 */
OUTPUT_ARCH("riscv")
ENTRY(_start)

STACK_SIZE = 1M;

MEMORY
{
	RAM (rwx) : ORIGIN = 0x80000000, LENGTH = 512M
}

SECTIONS
{
	.text : {
		KEEP(*(.text.init))
		*(.text .text.*)
	} > RAM

	.rodata : ALIGN(8) {
		*(.rodata .rodata.*)
		*(.srodata .srodata.*)
	} > RAM

	.preinit_array : ALIGN(8) {
		PROVIDE_HIDDEN(__preinit_array_start = .);
		KEEP(*(.preinit_array))
		PROVIDE_HIDDEN(__preinit_array_end = .);
	} > RAM

	.init_array : ALIGN(8) {
		PROVIDE_HIDDEN(__init_array_start = .);
		KEEP(*(SORT(.init_array.*)))
		KEEP(*(.init_array))
		PROVIDE_HIDDEN(__init_array_end = .);
	} > RAM

	.fini_array : ALIGN(8) {
		PROVIDE_HIDDEN(__fini_array_start = .);
		KEEP(*(SORT(.fini_array.*)))
		KEEP(*(.fini_array))
		PROVIDE_HIDDEN(__fini_array_end = .);
	} > RAM

	.data : ALIGN(8) {
		*(.data .data.*)
		. = ALIGN(8);
		PROVIDE(__global_pointer$ = . + 0x800);
		*(.sdata .sdata.*)
	} > RAM

	.bss (NOLOAD) : ALIGN(8) {
		__bss_start = .;
		*(.sbss .sbss.*)
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(8);
		__bss_end = .;
	} > RAM

	/* heap grows up from _end, stack sits at the end of RAM */
	. = ALIGN(16);
	_end = .;
	PROVIDE(end = .);

	__stack_top = ORIGIN(RAM) + LENGTH(RAM);
	__heap_end = __stack_top - STACK_SIZE;

	/DISCARD/ : { *(.note.*) *(.comment) }
}
