/*
 * This file is part of Game of Life (https://github.com/fabiangreffrath/gol).
 * Copyright © 2023, Fabian Greffrath.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "SDL3/SDL.h"

#include "crc32.h"
#include "gol.h"
#include "parse.h"

static const char title[] = "Game of Life";

static SDL_Window *window;
static SDL_Renderer *renderer;

static int myargc;
static char **myargv;

unsigned char grid[SIZEUNIT][SIZEUNIT];
static unsigned char neighbours[SIZEUNIT][SIZEUNIT];
static unsigned int col_offset;

#define EACH_CELL \
  for (int x = 0; x < SIZEUNIT; x++) \
    for (int y = 0; y < SIZEUNIT; y++)

static int init_grid(char *filename)
{
  srand(time(NULL));

  col_offset = rand();

  memset(grid, 0, sizeof(grid));

  if (filename == NULL)
  {
    EACH_CELL
    {
      if (rand() < RAND_MAX / 4)
      {
        grid[x][y] = ALIVE;
      }
    }

    return 0;
  }
  else
    return parse_file(filename);
}

static unsigned int number_of_neighbours_border(int x, int y)
{
  unsigned int n = 0;

  if (x > 0 && y > 0)
    if (grid[x-1][y-1] & ALIVE)
      n++;
  if (x > 0)
    if (grid[x-1][y  ] & ALIVE)
      n++;
  if (x > 0 && y < SIZEMASK)
    if (grid[x-1][y+1] & ALIVE)
      n++;
  if (y > 0)
    if (grid[x  ][y-1] & ALIVE)
      n++;
  if (y < SIZEMASK)
    if (grid[x  ][y+1] & ALIVE)
      n++;
  if (x < SIZEMASK && y > 0)
    if (grid[x+1][y-1] & ALIVE)
      n++;
  if (x < SIZEMASK)
    if (grid[x+1][y  ] & ALIVE)
      n++;
  if (x < SIZEMASK && y < SIZEMASK)
    if (grid[x+1][y+1] & ALIVE)
      n++;

  return n;
}

static unsigned int number_of_neighbours_torus(int x, int y)
{
  unsigned int n = 0;

  if (grid[(x-1) & SIZEMASK][(y-1) & SIZEMASK] & ALIVE)
    n++;
  if (grid[(x-1) & SIZEMASK][(y  ) & SIZEMASK] & ALIVE)
    n++;
  if (grid[(x-1) & SIZEMASK][(y+1) & SIZEMASK] & ALIVE)
    n++;
  if (grid[(x  ) & SIZEMASK][(y-1) & SIZEMASK] & ALIVE)
    n++;
  if (grid[(x  ) & SIZEMASK][(y+1) & SIZEMASK] & ALIVE)
    n++;
  if (grid[(x+1) & SIZEMASK][(y-1) & SIZEMASK] & ALIVE)
    n++;
  if (grid[(x+1) & SIZEMASK][(y  ) & SIZEMASK] & ALIVE)
    n++;
  if (grid[(x+1) & SIZEMASK][(y+1) & SIZEMASK] & ALIVE)
    n++;

  return n;
}

static unsigned int (*number_of_neighbours)(int x, int y) = number_of_neighbours_border;

static int survival_condition(int x, int y)
{
  const unsigned int n = neighbours[x][y];

  if (grid[x][y] & ALIVE)
    return (n == 2 || n == 3);
  else
    return (n == 3);
}

static void draw_grid (void)
{
  enum {R, G, B};

  static const Uint8 colors[8][3] = {
    {0x55, 0x57, 0x53}, /* Aluminium */
    {0xcc, 0x00, 0x00}, /* Scarlet Red */
    {0x75, 0x50, 0x7b}, /* Plum */
    {0x34, 0x65, 0xa4}, /* Sky Blue */
    {0x73, 0xd2, 0x16}, /* Chameleon */
    {0xc1, 0x7d, 0x11}, /* Chocolate */
    {0xf5, 0x79, 0x00}, /* Orange */
    {0xed, 0xd4, 0x00}, /* Butter */
  };

  SDL_SetRenderDrawColor(renderer, 32, 32, 32, SDL_ALPHA_OPAQUE);
  SDL_RenderClear(renderer);

  EACH_CELL
  {
    if (grid[x][y] & ALIVE)
    {
      const Uint8 *const color = colors[(neighbours[x][y] + col_offset) & 7];
      SDL_SetRenderDrawColor(renderer, color[R], color[G], color[B], SDL_ALPHA_OPAQUE);
      SDL_RenderPoint(renderer, x, y);
    }
  }

  SDL_RenderPresent(renderer);
}

#define HISTORY 32

static uint32_t crc[HISTORY];

static int sequence_detected (unsigned int step)
{
  size_t i;

  for (i = 0; i < sizeof(crc)/sizeof(*crc); i++)
  {
    if (i != step && crc[i] == crc[step])
    {
      return 1;
    }
  }

  return 0;
}

static int command_line_parameter (const char *parm)
{
  int i;

  for (i = 1; i < myargc; i++)
  {
    if (strcmp(myargv[i], parm) == 0)
    {
      return i;
    }
  }

  return 0;
}

static int wait_for_quit (Uint32 ms)
{
  const Uint64 end = SDL_GetTicks() + ms;
  SDL_Event event;

  for (Uint64 now = SDL_GetTicks(); now < end; now = SDL_GetTicks())
  {
    if (SDL_WaitEventTimeout(&event, (Sint32) (end - now)) &&
        (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
         event.type == SDL_EVENT_KEY_DOWN ||
         event.type == SDL_EVENT_QUIT))
    {
      return 1;
    }
  }

  return 0;
}

int main (int argc, char **argv)
{
  int quit = 0;
  int step = 0, alive = 0;
  char msg[64];
  int flags = SDL_WINDOW_RESIZABLE;
  char *filename = NULL;
  int p;

  myargc = argc;
  myargv = argv;

  if (command_line_parameter("-fullscreen"))
  {
    flags = SDL_WINDOW_FULLSCREEN;
  }

  if (command_line_parameter("-torus"))
  {
    number_of_neighbours = number_of_neighbours_torus;
  }

  if ((p = command_line_parameter("-pattern")))
  {
    if (p + 1 < myargc)
    {
      filename = myargv[p + 1];
    }
    else
    {
      fprintf(stderr, "-pattern requires a file name\n");
      return 1;
    }
  }

  if (init_grid(filename))
    return 1;

  if (!SDL_Init(SDL_INIT_VIDEO))
  {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }

  if (!SDL_CreateWindowAndRenderer(title, SIZEUNIT, SIZEUNIT, flags, &window, &renderer))
  {
    fprintf(stderr, "SDL_CreateWindowAndRenderer: %s\n", SDL_GetError());
    SDL_Quit();
    return 1;
  }

  SDL_SetRenderLogicalPresentation(renderer, SIZEUNIT, SIZEUNIT, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_SetRenderVSync(renderer, SDL_RENDERER_VSYNC_ADAPTIVE);
  SDL_RenderPresent(renderer);
  SDL_SyncWindow(window);

  while (!quit)
  {
    crc[step & (HISTORY - 1)] = crc32(grid, SIZEUNIT * SIZEUNIT);

    alive = 0;
    EACH_CELL
    {
      neighbours[x][y] = number_of_neighbours(x, y);

      if (survival_condition(x, y))
      {
        grid[x][y] |= SURVIVE;
        alive++;
      }
    }

    draw_grid();

    EACH_CELL
    {
      grid[x][y] >>= 1;
    }

    if (wait_for_quit(step ? 67 : 2000))
    {
      quit = 1;
    }

    if (alive == 0 || sequence_detected(step & (HISTORY - 1)))
    {
      quit = 1;
    }

    step++;
  }

  snprintf(msg, sizeof(msg), "%s: %d cells alive after %d steps.", title, alive, step);
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, title, msg, window);
  puts(msg);

  return 0;
}
