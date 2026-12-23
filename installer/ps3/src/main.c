/*
 * The Editions Builder for the PS3: builds an edition from the player's disc images in /dev_hdd0/PS2ISO with the
 * installer core, in-process, behind screens for the controller. The same code runs as a preview on a computer
 * (platform_pc.c).
 */
#include <stdio.h>
#include <string.h>

#include <SDL.h>

#include "client.h"
#include "platform.h"
#include "screens.h"
#include "script.h"
#include "session.h"
#include "thread.h"
#include "ui.h"
#include "update.h"

static Screens screens;
static Session session;

const char *preview_state(void)
{
    return screens_state(&screens, &session);
}

/* Shown when the builder cannot even start: on the PS3, the TTY is the only place left to say why. */
static int fail(const char *what, const char *why)
{
    fprintf(stderr, "editions builder: %s: %s\n", what, why);
    return 1;
}

int main(int argc, char **argv)
{
    Places places;
    if (!platform_open(argc, argv, &places)) {
        return fail("start", "the controller or the folders");
    }
    /* SDL for its clock, and for SDL_ttf; the drawing is the graphics chip's (draw.h) */
    if (SDL_Init(SDL_INIT_TIMER) != 0) {
        return fail("start", SDL_GetError());
    }
    char error[300];
    int width, height;
    if (!draw_open(&width, &height, error, sizeof error)) {
        return fail("video", error);
    }
    printf("display: %dx%d\n", width, height);
    if (!ui_open(width, height, places.fonts, error, sizeof error)) {
        return fail("fonts", error);
    }
    Client *client = client_open(places.payload, places.data, error, sizeof error);
    screens_open(&screens, places.art);
    if (client != NULL) {
        session_open(&session, client, &places);
    } else {
        memset(&session, 0, sizeof session);
        snprintf(session.problem, sizeof session.problem,
                 "The edition's files beside the builder could not be read (%s). Install the builder again.", error);
    }

    unsigned held = 0;
    bool update_started = false;
    Uint32 timing_since = SDL_GetTicks(), frame_started = timing_since, slowest = 0;
    unsigned timed_frames = 0;
    /* the PPU's part of a frame (the screen's work and its triangles sent), apart from the wait for the flip, which
       holds the RSX's drawing and the TV's refresh: microseconds, summed and the most */
    double work_total = 0, work_most = 0;
    const double per_us = (double)SDL_GetPerformanceFrequency() / 1e6;
    while (!platform_quitting() && !screens.quit && !script_quitting()) {
        /* into the log, every 5 seconds: how long frames take */
        Uint32 now_ms = SDL_GetTicks();
        slowest = now_ms - frame_started > slowest ? now_ms - frame_started : slowest;
        frame_started = now_ms;
        timed_frames++;
        if (now_ms - timing_since >= 5000) {
            printf("frames: %u ms each, slowest %u ms; the PPU's work %.1f ms each, at most %.1f ms; on %s\n",
                   (unsigned)((now_ms - timing_since) / timed_frames), (unsigned)slowest,
                   work_total / timed_frames / 1000, work_most / 1000, screens_state(&screens, &session));
            timing_since = now_ms;
            timed_frames = 0;
            slowest = 0;
            work_total = work_most = 0;
        }
        Uint64 work_started = SDL_GetPerformanceCounter();
        unsigned now = platform_pad() | script_pad();
        unsigned pressed = now & ~held;
        held = now;
        if (client != NULL) {
            session_update(&session);
        }
        /* the update check, once the payload has said which version this is */
        if (session.have_edition && !update_started) {
            update_start(session.version, places.certificates, places.packages);
            update_started = true;
        }
        screens_frame(&screens, &session, pressed);
        ui_finish();
        double work = (double)(SDL_GetPerformanceCounter() - work_started) / per_us;
        work_total += work;
        work_most = work > work_most ? work : work_most;
        SDL_Surface *shot = draw_end(script_shot_due());
        script_save_shot(shot);
    }

    /* Leaving: what runs in the background is stopped, and the screen says so from the first frame, with the
       console's callbacks served, so the PS button still answers. A download ends and deletes its .part file; a
       build is cancelled, and the core deletes its unfinished image; a disc check is cancelled within one read of
       the image (its hash is stored only once complete); the scan stops after the image it is reading. */
    printf("closing\n");
    update_cancel();
    if (client != NULL) {
        session_stop(&session);
        do {
            platform_pad();
            session_update(&session);
            screens_closing(&screens, &session);
            ui_finish();
            draw_end(false);
        } while (session_busy(&session));
    }
    update_close();
    printf("closing: the background work has ended\n");
    session_close(&session);
    client_close(client);
    ui_close();
    draw_close();
    SDL_Quit();
    platform_exit();
}
