#ifndef _SCREEN_
#define _SCREEN_
#include "buffer.h"
#include "state.h"
//#include "cli.h"


typedef struct Screen{
    Buffer** buf_list;
    int buf_count;
    int focus;
    //CLI* cli;
} Screen;

void screen_init(Screen* s);
void screen_free(Screen* s);
void render_screen(Screen* s);
void add_buf(Screen*s, Buffer*buf);
void render_state(Screen* s);


void render_cli();

#endif