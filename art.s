.section .rodata
.balign 4
.global tape_art
.type tape_art, STT_OBJECT
tape_art:
.incbin "art/neon.rle"
.size tape_art, .-tape_art
.balign 4
.global tape_poses
.type tape_poses, STT_OBJECT
tape_poses:
.incbin "art/poses.rgb565"
.size tape_poses, .-tape_poses
