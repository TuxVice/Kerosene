// the resources Kerosene.rc builds into Kerosene.asi (NPCLIST, NPCPICS), for FindResourceW (modules.cpp)
// .incbin finds them under src/ (CMakeLists.txt passes it to the assembler)

    .section .rodata.kero_resources, "a"
    .p2align 4
    .globl kero_res_npclist, kero_res_npclist_end
    .hidden kero_res_npclist, kero_res_npclist_end
kero_res_npclist:
    .incbin "npcclothes/list.bin"
kero_res_npclist_end:

    .p2align 4
    .globl kero_res_npcpics, kero_res_npcpics_end
    .hidden kero_res_npcpics, kero_res_npcpics_end
kero_res_npcpics:
    .incbin "npcclothes/pics.bin"
kero_res_npcpics_end:

    .section .note.GNU-stack, "", @progbits
