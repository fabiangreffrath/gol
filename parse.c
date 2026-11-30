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
#include <string.h>
#include <ctype.h>

#include "gol.h"

#define SET_ALIVE(x, y) \
  do \
  { \
    if (x >= 0 && x < SIZEUNIT && \
        y >= 0 && y < SIZEUNIT) \
    { \
      grid[x][y] = ALIVE; \
      cells++; \
    } \
    else \
    { \
      error = "pattern does not fit into the grid"; \
      return 1; \
    } \
  } while(0)

enum
{
  FORMAT_PLAINTEXT,
  FORMAT_RLE,
  FORMAT_LIFE105,
  FORMAT_LIFE106
};

static int x, y, cells;
static char line[1024], *p = NULL;
static const char *error;

/* Rejects offsets that cannot fit into the grid, which also prevents overflows when adding them to the center. */
static int bad_offset (int a, int b)
{
  if (a < -SIZEUNIT || a > SIZEUNIT || b < -SIZEUNIT || b > SIZEUNIT)
  {
    error = "coordinates exceed the grid size";
    return 1;
  }

  return 0;
}

/* Determines the width and height of the pattern in the remaining lines. */
static void plaintext_size (FILE *file, int *w, int *h)
{
  int row = 0;

  *w = *h = 0;

  while (fgets(line, sizeof(line), file) != NULL)
  {
    if (line[0] == '!' || line[0] == '#')
      continue;

    const int len = (int) strcspn(line, "\r\n");

    if (len > 0)
    {
      *h = row + 1;

      if (len > *w)
        *w = len;
    }

    row++;
  }
}

/* Guesses the format from the headers, or else from the first line of data. */
static int detect_format (FILE *file)
{
  int format = FORMAT_PLAINTEXT;

  while (fgets(line, sizeof(line), file) != NULL)
  {
    int w, h;

    if (strncmp(line, "#Life 1.06", 10) == 0)
      format = FORMAT_LIFE106;
    else if (strncmp(line, "#Life 1.05", 10) == 0)
      format = FORMAT_LIFE105;
    else if (sscanf(line, "x = %d, y = %d", &w, &h) == 2)
      format = FORMAT_RLE;
    else if (line[0] == '#' || line[0] == '!' || line[0] == '\r' || line[0] == '\n')
      continue;
    else if (strpbrk(line, "$!") != NULL)
      format = FORMAT_RLE;
    else if (isdigit((unsigned char) line[0]) || line[0] == '-' || line[0] == '+')
      format = FORMAT_LIFE106;

    break;
  }

  rewind(file);

  return format;
}

/* RLE parser */
static int parse_rle (FILE *file)
{
  int x0 = cx, y0 = cy;
  int count = 0, i;

  x = x0;
  y = y0;

  while (fgets(line, sizeof(line), file) != NULL)
  {
    int w, h;

    if (line[0] == '#')
      continue;

    if (sscanf(line, "x = %d, y = %d", &w, &h) == 2)
    {
      x0 = cx - w / 2;
      y0 = cy - h / 2;

      x = x0;
      y = y0;

      continue;
    }

    for (p = line; *p; p++)
    {
      *p = toupper((unsigned char) *p);

      if (*p >= '0' && *p <= '9')
      {
        count = count * 10 + (*p - '0');

        if (count > SIZEUNIT)
        {
          error = "run length exceeds the grid size";
          return 1;
        }
      }
      if (*p >= 'A' && *p <= 'Z')
      {
        if (count == 0)
          count = 1;

        for (i = 0; i < count; i++, x++)
        {
          if (*p != 'B')
            SET_ALIVE(x, y);
        }

        count = 0;
      }
      if (*p == '$')
      {
        if (count == 0)
          count = 1;

        x = x0;
        y += count;

        count = 0;
      }
      if (*p == '!')
        return 0;
    }
  }

  return 0;
}

/* Plaintext parser, the pattern is centered in the grid */
static int parse_plaintext (FILE *file)
{
  int w, h;

  plaintext_size(file, &w, &h);
  rewind(file);

  const int x0 = cx - w / 2;
  y = cy - h / 2;

  while (fgets(line, sizeof(line), file) != NULL)
  {
    if (line[0] == '!' || line[0] == '#')
      continue;

    x = x0;

    for (p = line; *p; p++, x++)
    {
      if (*p == 'O' || *p == 'o' || *p == '*')
        SET_ALIVE(x, y);
    }

    y++;
  }

  return 0;
}

/* Life 1.05 parser */
static int parse_life105 (FILE *file)
{
  int x0 = cx;

  y = cy;

  while (fgets(line, sizeof(line), file) != NULL)
  {
    if (line[0] == '#')
    {
      int bx, by;

      if (sscanf(line, "#P %d %d", &bx, &by) == 2)
      {
        if (bad_offset(bx, by))
          return 1;

        x0 = cx + bx;
        y = cy + by;
      }

      continue;
    }

    x = x0;

    for (p = line; *p; p++, x++)
    {
      if (*p == '*')
        SET_ALIVE(x, y);
    }

    y++;
  }

  return 0;
}

/* Life 1.06 parser */
static int parse_life106 (FILE *file)
{
  while (fgets(line, sizeof(line), file) != NULL)
  {
    if (line[0] == '#')
      continue;

    if (sscanf(line, "%d %d", &x, &y) == 2)
    {
      if (bad_offset(x, y))
        return 1;

      SET_ALIVE(cx+x, cy+y);
    }
  }

  return 0;
}

int parse_file (char *filename)
{
  FILE *file;
  int ret;

  if (filename == NULL)
    return 1;

  file = fopen(filename, "r");
  if (file == NULL)
  {
    perror(filename);
    return 1;
  }

  cells = 0;
  error = NULL;

  switch (detect_format(file))
  {
    case FORMAT_RLE:
      ret = parse_rle(file);
      break;
    case FORMAT_LIFE105:
      ret = parse_life105(file);
      break;
    case FORMAT_LIFE106:
      ret = parse_life106(file);
      break;
    default:
      ret = parse_plaintext(file);
      break;
  }

  fclose(file);

  if (ret == 0 && cells == 0)
  {
    error = "no live cells found";
    ret = 1;
  }

  if (ret != 0)
    fprintf(stderr, "%s: %s\n", filename, error);

  return ret;
}
