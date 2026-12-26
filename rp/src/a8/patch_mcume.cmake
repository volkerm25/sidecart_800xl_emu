# Writes a copy of a MCUME pico800 source file into the build directory with
# fixes applied. The submodule itself stays untouched.
#
# Input:  MCUME_SOURCE (the original file), MCUME_PATCHED (output path)
# The file name picks the fixes. Every replacement must find its text, or the
# build stops.
#
# cpu.c: the ESC opcodes. Atari800 uses the otherwise unused opcodes $F2
# (ESC #code) and $D2 (ESC #code, then RTS) as traps into the emulator,
# which is how it serves the OS's SIO calls from disk images. pico800 keeps
# both opcodes but defines ESC_Run as nothing. Here it calls a8esc_run
# (rp/src/a8/a8sio.c), with the CPU registers up to date in CPU_regA etc.
# before the call and taken back after it.
#
# antic.c: the 130XE's separate ANTIC access. With PAGED_MEM ANTIC reads the
# screen, the character set and the missiles through MEMORY_dGetByte, which
# is the CPU's view of memory; only the display list and the players honour
# ANTIC_xe_ptr, the 16 KB ANTIC sees at $4000-$7FFF when that differs from
# the CPU's view. Here every ANTIC read goes through a8machine_anticGetByte
# (rp/src/a8/a8machine.c), which honours it too.

file(READ "${MCUME_SOURCE}" source)
get_filename_component(name "${MCUME_SOURCE}" NAME)

function(mcume_replace from to)
    string(FIND "${source}" "${from}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "patch_mcume: text not found in ${name}:\n${from}")
    endif()
    string(REPLACE "${from}" "${to}" patched "${source}")
    set(source "${patched}" PARENT_SCOPE)
endfunction()

if(name STREQUAL "cpu.c")

mcume_replace(
    "#include \"memory.h\"\n\n#define ESC_Run(x)\n"
    "#include \"memory.h\"\n\nvoid a8esc_run(UBYTE code);\n#define ESC_Run(x) a8esc_run(x)\n")

elseif(name STREQUAL "antic.c")

mcume_replace(
    "#include \"memory.h\"\n#include \"pokey.h\"\n"
    "#include \"memory.h\"\n#include \"pokey.h\"\n\nUBYTE a8machine_anticGetByte(UWORD addr);\n#undef MEMORY_GetByte\n#define MEMORY_GetByte(addr) a8machine_anticGetByte(addr)\n#undef MEMORY_dGetByte\n#define MEMORY_dGetByte(addr) a8machine_anticGetByte(addr)\n")

else()
    message(FATAL_ERROR "patch_mcume: no fixes for ${name}")
endif()

file(WRITE "${MCUME_PATCHED}" "${source}")
