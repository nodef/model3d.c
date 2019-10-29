/*
 * m3dview/sdl.c
 *
 * Copyright (C) 2019 bzt (bztsrc@gitlab)
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without
 * restriction, including without limitation the rights to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell copies
 * of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *
 * @brief SDL2 interface for the simple portable Model 3D viewer
 * https://gitlab.com/bztsrc/model3d
 *
 */

#include "viewer.h"
#include <gl.h>
#include <SDL.h>

SDL_Window *window;
int running = 1, px = 0, py = 0;

/**
 * Set window title
 */
void set_title(char *title)
{
    SDL_SetWindowTitle(window, title);
}

/**
 * Main procedure. Set up and main loop
 */
int main(int argc, char **argv)
{
    SDL_Event e;
    SDL_GLContext ctx;

    load(argc, argv);
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)) error("unable to initialize SDL");
    SDL_GL_LoadLibrary(NULL);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetSwapInterval(1);
    if(!(window = SDL_CreateWindow(wintitle, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, screenw, screenh,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE)))
        error("unable to create SDL window");
    ctx = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, ctx);
    setupgl();
    while(running) {
        /* hadle events */
        if(SDL_PollEvent(&e)) {
            switch(e.type) {
                case SDL_QUIT: running = 0; break;
                case SDL_KEYDOWN:
                    switch(e.key.keysym.sym) {
                        case SDLK_ESCAPE: running = 0; break;
                        case SDLK_UP: mousex = 0; mousey = -10; mousemove = 1; break;
                        case SDLK_DOWN: mousex = 0; mousey = 10; mousemove = 1; break;
                        case SDLK_LEFT: mousex = -10; mousey = 0; mousemove = 1; break;
                        case SDLK_RIGHT: mousex = 10; mousey = 0; mousemove = 1;; break;
                        case SDLK_PAGEUP: actionid--; break;
                        case SDLK_TAB:
                        case SDLK_PAGEDOWN: actionid++; break;
                        case SDLK_COMMA: prevframe(); break;
                        case SDLK_PERIOD: nextframe(); break;
                        case SDLK_SPACE: continous(); break;
                        case SDLK_0:
                        case SDLK_1:
                        case SDLK_2:
                        case SDLK_3:
                        case SDLK_4:
                        case SDLK_5:
                        case SDLK_6:
                        case SDLK_7:
                        case SDLK_8:
                        case SDLK_9: fpsdiv(key-SDLK_0); break;
                    }
                break;
                case SDL_WINDOWEVENT:
                    switch(e.window.event) {
                        case SDL_WINDOWEVENT_CLOSE: running = 0; break;
                        case SDL_WINDOWEVENT_RESIZED:
                        case SDL_WINDOWEVENT_SIZE_CHANGED:
                            screenw = e.window.data1;
                            screenh = e.window.data2;
                            glViewport(0, 0, screenw, screenh);
                        break;
                    }
                break;
                case SDL_MOUSEMOTION:
                    mousex = e.motion.x - px;
                    mousey = e.motion.y - py;
                    px = e.motion.x; py = e.motion.y;
                    mousemove = mousebtn;
                break;
                case SDL_MOUSEBUTTONDOWN:
                    if(e.button.button == 1) mousebtn = 1;
                    if(e.button.button == 2) zoomout();
                    if(e.button.button == 3) zoomin();
                break;
                case SDL_MOUSEBUTTONUP:
                    mousebtn = 0;
                break;
                case SDL_MOUSEWHEEL:
                    if(e.wheel.y < 0) zoomout();
                    else zoomin();
                break;
            }
        }
        /* render scene */
        display(SDL_GetTicks());
        SDL_GL_SwapWindow(window);
    }
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(window);
    SDL_VideoQuit();
    SDL_GL_UnloadLibrary();
    SDL_Quit();
    cleanup();
    return 0;
}
