	.include "asm/macros/asm.inc"

	.section script_data, "aw"

	.align 2
gMysteryEventScriptCmdTable::
	emit_ptr MEScrCmd_nop                 /* 0x00*/
	emit_ptr MEScrCmd_checkcompat         /* 0x01*/
	emit_ptr MEScrCmd_end                 /* 0x02*/
	emit_ptr MEScrCmd_setmsg              /* 0x03*/
	emit_ptr MEScrCmd_setstatus           /* 0x04*/
	emit_ptr MEScrCmd_runscript           /* 0x05*/
	emit_ptr MEScrCmd_initramscript       /* 0x06*/
	emit_ptr MEScrCmd_setenigmaberry      /* 0x07*/
	emit_ptr MEScrCmd_giveribbon          /* 0x08*/
	emit_ptr MEScrCmd_givenationaldex     /* 0x09*/
	emit_ptr MEScrCmd_addrareword         /* 0x0a*/
	emit_ptr MEScrCmd_setrecordmixinggift /* 0x0b*/
	emit_ptr MEScrCmd_givepokemon         /* 0x0c*/
	emit_ptr MEScrCmd_addtrainer          /* 0x0d*/
	emit_ptr MEScrCmd_enableresetrtc      /* 0x0e*/
	emit_ptr MEScrCmd_checksum            /* 0x0f*/
	emit_ptr MEScrCmd_crc                 /* 0x10*/
gMysteryEventScriptCmdTableEnd::
