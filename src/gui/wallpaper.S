.section .rodata
.balign 16
.global g_wallpaper_data
.type g_wallpaper_data, @object
g_wallpaper_data:
.incbin "build/obsinos-wallpaper.bgra"
.global g_wallpaper_data_end
.type g_wallpaper_data_end, @object
g_wallpaper_data_end:
.size g_wallpaper_data, g_wallpaper_data_end - g_wallpaper_data
.section .note.GNU-stack,"",@progbits
