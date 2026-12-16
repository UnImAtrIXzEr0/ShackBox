/* The screen simulator's window, with SDL2 (zlib licence): the screen at
 * N times its size, in step with the clock on the wall. The mouse is the
 * touch panel, the wheel the MAIN dial, the keys the radio's
 * (docs/SIMULATOR.md has the table); F12 a shot into the output folder.
 * Built only when sdl2-config is there (sim/sim.mk, SDL). */
#include <stdio.h>
#include "board.h"
#include "sim.h"
#include "ui_cmd.h"

#ifndef SIM_SDL

int sim_window(int scale)
{
    (void)scale;
    fprintf(stderr, "sim: built without SDL2 (apt install libsdl2-dev, then make -C src sim)\n");
    return -1;
}

#else

#include <SDL.h>

/* the keyboard as the radio's keys and dials ("ui key NAME", "ui dial NAME N"; the
 * MAIN dial gives 4 counts a detent) */
static const struct { SDL_Keycode key; const char *line; } keys[] = {
    { SDLK_m, "key MENU" },         { SDLK_f, "key FUNCTION" },     { SDLK_q, "key QUICK" },
    { SDLK_ESCAPE, "key EXIT" },    { SDLK_BACKSPACE, "key EXIT" }, { SDLK_s, "key M.SCOPE" },
    { SDLK_c, "key CALL" },         { SDLK_r, "key RIT/dTX" },      { SDLK_p, "key MPAD" },
    { SDLK_a, "key AUTO_TUNE" },    { SDLK_x, "key XFC" },          { SDLK_v, "key VOX" },
    { SDLK_n, "key SCAN" },         { SDLK_k, "key SPEECH" },       { SDLK_RETURN, "key MULTI_push" },
    { SDLK_t, "key TWIN_PBT_push" }, { SDLK_g, "key AF/RF-SQL_push" },
    { SDLK_UP, "dial MAIN 4" },     { SDLK_DOWN, "dial MAIN -4" },
    { SDLK_RIGHT, "dial MULTI 1" }, { SDLK_LEFT, "dial MULTI -1" },
    { SDLK_PAGEUP, "dial AF 4" },   { SDLK_PAGEDOWN, "dial AF -4" },
    { SDLK_HOME, "dial PBT 1" },    { SDLK_END, "dial PBT -1" },
};

static void send(const char *line)
{
    char t[64];

    snprintf(t, sizeof t, "%s", line);
    ui_remote_input(t);
}

static void touch(const char *how, int x, int y, int scale)
{
    char t[48];

    x /= scale, y /= scale;
    if (x < 0 || y < 0 || x >= LCD_W || y >= LCD_H)
        return;
    snprintf(t, sizeof t, "touch %s %d %d", how, x, y);
    ui_remote_input(t);
}

int sim_window(int scale)
{
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    int down = 0, shots = 0;
    Uint32 wall0;
    uint32_t sim0;

    if (SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "sim: SDL: %s\n", SDL_GetError());
        return -1;
    }
    win = SDL_CreateWindow("ShackBox screen simulator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           LCD_W * scale, LCD_H * scale, 0);
    ren = win ? SDL_CreateRenderer(win, -1, 0) : 0;
    tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, LCD_W, LCD_H) : 0;
    if (!tex) {
        fprintf(stderr, "sim: SDL: %s\n", SDL_GetError());
        SDL_Quit();
        return -1;
    }
    wall0 = SDL_GetTicks();
    sim0 = sim_ms;
    for (;;) {
        SDL_Event e;

        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT:
                SDL_DestroyTexture(tex);
                SDL_DestroyRenderer(ren);
                SDL_DestroyWindow(win);
                SDL_Quit();
                return 0;
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.button == SDL_BUTTON_LEFT) {
                    down = 1;
                    touch("down", e.button.x, e.button.y, scale);
                }
                break;
            case SDL_MOUSEMOTION:
                if (down)
                    touch("move", e.motion.x, e.motion.y, scale);
                break;
            case SDL_MOUSEBUTTONUP:
                if (e.button.button == SDL_BUTTON_LEFT && down) {
                    down = 0;
                    touch("up", e.button.x, e.button.y, scale);
                }
                break;
            case SDL_MOUSEWHEEL: {
                char t[32];

                if (SDL_GetModState() & KMOD_SHIFT)
                    snprintf(t, sizeof t, "dial MULTI %d", e.wheel.y);
                else                    /* MAIN: 4 counts a detent */
                    snprintf(t, sizeof t, "dial MAIN %d", e.wheel.y * 4);
                if (e.wheel.y)
                    send(t);
                break;
            }
            case SDL_KEYDOWN:
                if (e.key.keysym.sym == SDLK_F12) {
                    char name[32];

                    snprintf(name, sizeof name, "window_%03d.png", ++shots);
                    sim_shot(name);
                    break;
                }
                for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++)
                    if (keys[i].key == e.key.keysym.sym)
                        send(keys[i].line);
                break;
            }
        }
        /* the radio's time kept to the wall's */
        while ((int32_t)(sim_ms - sim0 - (SDL_GetTicks() - wall0)) < 0)
            sim_step();
        SDL_UpdateTexture(tex, 0, sim_fb, LCD_W * 2);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, 0, 0);
        SDL_RenderPresent(ren);
        SDL_Delay(15);
    }
}

#endif
