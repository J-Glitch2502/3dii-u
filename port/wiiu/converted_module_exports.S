.extern converter_bind

.section .fexports, "ax", @0x80000001
.align 4

.long 1
.long 0xe7eb198c

.long converter_bind
.long 0x10

.string "converter_bind"
