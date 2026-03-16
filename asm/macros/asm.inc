.ifndef _asm_inc_guard
.set _asm_inc_guard, 1

	.macro emit_ptr value:req
	.ifdef PTR64
	.quad \value
	.else
	.int \value
	.endif
	.endm

	.macro inc x:req
	.set \x, \x + 1
	.endm

	.macro enum_start x=0
	.set __enum__, \x
	.endm

	.macro enum constant:req
	.set \constant, __enum__
	inc __enum__
	.endm

	/* Define STR_VAR symbols for clang-as compatibility.
	   The stringvar macro compares against these; only distinctness matters. */
	.set STR_VAR_1, 0xFD02
	.set STR_VAR_2, 0xFD03
	.set STR_VAR_3, 0xFD04

.endif
