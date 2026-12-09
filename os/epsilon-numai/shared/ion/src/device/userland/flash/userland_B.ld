INCLUDE board.ld

EPSILON_OFFSET = SlotBOffset;
ALLOW_INIT_ARRAY = 1;

UserlandVirtualOrigin = 0x90020000;
UserlandLength = 0x3d0000;

INCLUDE userland_shared.ld
