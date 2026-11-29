        .section .rodata
        .globl _tabletop_planes
_tabletop_planes:
        .incbin "src/board.planar"
        .even
