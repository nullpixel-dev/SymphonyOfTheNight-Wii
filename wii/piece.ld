/* SPDX-License-Identifier: GPL-3.0-only
   A piece of the game's code on its own: made for one address in the program (ROOM), its table's place first */
SECTIONS
{
  . = ROOM;
  .piece : { KEEP(*(.head)) *(.text .text.* .gnu.linkonce.t.*) *(.rodata .rodata.* .gnu.linkonce.r.*) *(.data.rel.ro .data.rel.ro.* .data .data.* .sdata .sdata.* .sdata2 .sdata2.*) *(.got .got2 .got.plt) *(.sbss .sbss.* .bss .bss.* COMMON) . = ALIGN(32); }
  /DISCARD/ : { *(.comment) *(.gnu.attributes) *(.note*) *(.eh_frame*) *(.gcc_except_table*) *(.debug*) }
}
