# TUI
sk_tui.c
sk_tui.h

# MAIN
Open file(optional)
Register SIGINT handler(when receiving SIGINT, jump to cleanup_exit)
Register SIGWINCH handler(when terminal size changes, turn the flag need_resize to 1)

enter_alt_screen

Loop
    check if need resize

cleanup_exit:
    exit_alt_screen
    release resource

# SCREEN FRAME BUFFER

# TODO: 
1. gap_buf
2. int type; in Buffer (to distinguish text_buffer and others)
3. saving files