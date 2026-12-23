/*
 * Draws the PS3 builder's XMB icon, ICON0.PNG (320x176): the desktop app's icon, a bolt-gold hexagonal nut on a
 * chamfered plate, centred on a clear background with no text (the XMB writes the builder's name beside it). It is
 * drawn at four times the size and averaged down, so its edges are smooth over whatever the XMB shows behind it.
 *
 *   ps3-icon OUT.png
 */
#include <math.h>
#include <stdio.h>

#include <SDL.h>
#include <SDL_image.h>

#define W 320
#define H 176
#define SS 4                    /* drawn at this many times the size */

static void colour(SDL_Renderer *renderer, Uint32 rgb, Uint8 alpha)
{
    SDL_SetRenderDrawColor(renderer, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, alpha);
}

/* A line THICK pixels wide, as a row of discs along it. */
static void thick_line(SDL_Renderer *renderer, double x1, double y1, double x2, double y2, double thick)
{
    double length = hypot(x2 - x1, y2 - y1);
    for (double t = 0; t <= length; t += 0.5) {
        double x = x1 + (x2 - x1) * t / length, y = y1 + (y2 - y1) * t / length;
        for (double dy = -thick / 2; dy <= thick / 2; dy += 0.5) {
            double half = sqrt(thick * thick / 4 - dy * dy);
            SDL_RenderDrawLine(renderer, (int)(x - half), (int)(y + dy), (int)(x + half), (int)(y + dy));
        }
    }
}

/* BIG (SS times the size) averaged down into SMALL, each colour weighted by its alpha, so clear pixels do not darken
   the edges. */
static void average_down(const SDL_Surface *big, SDL_Surface *small)
{
    for (int y = 0; y < H; y++) {
        Uint32 *into = (Uint32 *)((Uint8 *)small->pixels + (size_t)y * (size_t)small->pitch);
        for (int x = 0; x < W; x++) {
            double r = 0, g = 0, b = 0, a = 0;
            for (int j = 0; j < SS; j++) {
                const Uint32 *row = (const Uint32 *)((const Uint8 *)big->pixels + (size_t)(y * SS + j) * (size_t)big->pitch);
                for (int i = 0; i < SS; i++) {
                    Uint32 p = row[x * SS + i];
                    double alpha = (double)(p >> 24) / 255.0;
                    r += alpha * (double)(p >> 16 & 0xFF);
                    g += alpha * (double)(p >> 8 & 0xFF);
                    b += alpha * (double)(p & 0xFF);
                    a += alpha;
                }
            }
            Uint32 out = 0;
            if (a > 0) {
                out = (Uint32)(a / (SS * SS) * 255 + 0.5) << 24 | (Uint32)(r / a + 0.5) << 16 |
                      (Uint32)(g / a + 0.5) << 8 | (Uint32)(b / a + 0.5);
            }
            into[x] = out;
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: ps3-icon OUT.png\n");
        return 2;
    }
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Surface *canvas = SDL_CreateRGBSurfaceWithFormat(0, W * SS, H * SS, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(canvas);
    colour(renderer, 0x000000, 0);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    /* the plate: two corners cut, as the desktop icon's, as tall as the icon leaves room for, centred */
    int size = 160 * SS, cut = 20 * SS;
    int px = (W * SS - size) / 2, py = (H * SS - size) / 2;
    colour(renderer, 0x0E141F, 255);
    for (int row = 0; row < size; row++) {
        int left = cut - row > 0 ? cut - row : 0;
        int right = row - (size - 1 - cut) > 0 ? row - (size - 1 - cut) : 0;
        SDL_RenderDrawLine(renderer, px + left, py + row, px + size - 1 - right, py + row);
    }
    /* its edge, a line all round */
    colour(renderer, 0x34425A, 255);
    const double corners[][2] = {{px + cut, py},          {px + size - 1, py}, {px + size - 1, py + size - 1 - cut},
                                 {px + size - 1 - cut, py + size - 1}, {px, py + size - 1}, {px, py + cut}};
    for (int i = 0; i < 6; i++) {
        const double *a = corners[i], *b = corners[(i + 1) % 6];
        thick_line(renderer, a[0], a[1], b[0], b[1], 1.5 * SS);
    }

    /* the nut: a hexagon and its hole, in bolt gold */
    double cx = px + size / 2.0, cy = py + size / 2.0, radius = size * 0.30;
    colour(renderer, 0xF2B53A, 255);
    for (int i = 0; i < 6; i++) {
        double a1 = -M_PI / 2 + i * M_PI / 3, a2 = -M_PI / 2 + (i + 1) * M_PI / 3;
        thick_line(renderer, cx + radius * cos(a1), cy + radius * sin(a1), cx + radius * cos(a2),
                   cy + radius * sin(a2), 9 * SS);
    }
    for (int i = 0; i < 72; i++) {
        double a1 = i * M_PI / 36, a2 = (i + 1) * M_PI / 36, r = radius * 0.36;
        thick_line(renderer, cx + r * cos(a1), cy + r * sin(a1), cx + r * cos(a2), cy + r * sin(a2), 9 * SS);
    }
    SDL_RenderPresent(renderer);

    SDL_Surface *icon = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
    average_down(canvas, icon);
    int saved = IMG_SavePNG(icon, argv[1]);
    if (saved != 0) {
        fprintf(stderr, "ps3-icon: %s\n", IMG_GetError());
    }
    SDL_FreeSurface(icon);
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(canvas);
    SDL_Quit();
    return saved == 0 ? 0 : 1;
}
