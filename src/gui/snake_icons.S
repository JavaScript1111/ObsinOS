.section .rodata
.balign 16
.global g_snake_icon_up
g_snake_icon_up:
.incbin "build/snake-icon-up.bgra"
.balign 16
.global g_snake_icon_right
g_snake_icon_right:
.incbin "build/snake-icon-right.bgra"
.balign 16
.global g_snake_icon_down
g_snake_icon_down:
.incbin "build/snake-icon-down.bgra"
.balign 16
.global g_snake_icon_left
g_snake_icon_left:
.incbin "build/snake-icon-left.bgra"
.balign 16
.global g_snake_icon_restart
g_snake_icon_restart:
.incbin "build/snake-icon-restart.bgra"
.balign 16
.global g_snake_icon_back
g_snake_icon_back:
.incbin "build/snake-icon-back.bgra"
.section .note.GNU-stack,"",@progbits
