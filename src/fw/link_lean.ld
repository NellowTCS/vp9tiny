MEMORY { FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 1M
         RAM  (rwx): ORIGIN = 0x20000000, LENGTH = 10K }
ENTRY(reset)
SECTIONS {
  .vectors : { LONG(ORIGIN(RAM)+LENGTH(RAM)); LONG(reset | 1); LONG(hf_handler | 1); LONG(hf_handler | 1); . = ALIGN(4); } > FLASH
  .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .data : { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  _sidata = LOADADDR(.data);
  .bss (NOLOAD) : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  _estack = ORIGIN(RAM)+LENGTH(RAM);
  /DISCARD/ : { *(.ARM.exidx*) *(.comment) }
}
