/* Goodix 5e0a image normalization. LGPL-2.1-or-later.
 * Copyright (C) 2026 The libfprint Goodix 5e0a contributors
 */
#pragma once

#include <glib.h>
#include <math.h>
#include <string.h>
#include "goodix5e0a.h"

/* Mean over a (2r+1)x(2r+1) window, clipped at the frame edges. */
static void
goodix5e0a_box_mean (const float *in, float *out, int r)
{
  const int width = GOODIX_5E0A_WIDTH, height = GOODIX_5E0A_HEIGHT;

  for (int y = 0; y < height; y++)
    {
      const int first_y = MAX (0, y - r);
      const int last_y = MIN (height - 1, y + r);
      const int rows = last_y - first_y + 1;
      float sums[GOODIX_5E0A_WIDTH] = { 0 };

      /* Adjacent output columns are independent. For each column, add samples
       * in the original top-to-bottom, left-to-right order to preserve rounding. */
      for (int yy = first_y; yy <= last_y; yy++)
        for (int dx = -r; dx <= r; dx++)
          for (int x = MAX (0, -dx); x < MIN (width, width - dx); x++)
            sums[x] += in[yy * width + x + dx];

      for (int x = 0; x < width; x++)
        {
          const int columns = MIN (width - 1, x + r) - MAX (0, x - r) + 1;
          out[y * width + x] = sums[x] / (columns * rows);
        }
    }
}

static gboolean
goodix5e0a_normalize_raw_frame (const guint16 *pix, guint8 *out_norm,
                              float *out_min, float *out_max)
{
  if (!pix || !out_norm)
    return FALSE;

  guint active = 0;

  for (int i = 0; i < GOODIX_5E0A_FRAME_SIZE; i++)
    if (pix[i] > 30)
      active++;

  if (active < 64)
    {
      memset (out_norm, 0, GOODIX_5E0A_FRAME_SIZE);
      return FALSE;
    }

  /* Issue #12: band-pass instead of a pure 3x3 high-pass. Some units carry
   * strong pixel-to-pixel noise that a 3x3 residual keeps in full while the
   * ~8-10 px ridge period mostly cancels, so smooth first (noise) and subtract
   * an 11x11 background (illumination), then scale to a fixed residual RMS. */
  g_autofree float *raw = g_new (float, GOODIX_5E0A_FRAME_SIZE);
  g_autofree float *smooth = g_new (float, GOODIX_5E0A_FRAME_SIZE);
  g_autofree float *background = g_new (float, GOODIX_5E0A_FRAME_SIZE);
  g_autofree float *residual = g_new (float, GOODIX_5E0A_FRAME_SIZE);
  float residual_min = G_MAXFLOAT, residual_max = -G_MAXFLOAT;

  for (int i = 0; i < GOODIX_5E0A_FRAME_SIZE; i++)
    raw[i] = pix[i];
  goodix5e0a_box_mean (raw, smooth, GOODIX_5E0A_BANDPASS_SMOOTH_RADIUS);
  goodix5e0a_box_mean (smooth, background, GOODIX_5E0A_BANDPASS_BACKGROUND_RADIUS);

  double sum_sq = 0.0;
  for (int i = 0; i < GOODIX_5E0A_FRAME_SIZE; i++)
    {
      float value = smooth[i] - background[i];
      residual[i] = value;
      sum_sq += (double) value * value;
      residual_min = MIN (residual_min, value);
      residual_max = MAX (residual_max, value);
    }

  float residual_range = residual_max - residual_min;
  float residual_rms = sqrtf ((float) (sum_sq / GOODIX_5E0A_FRAME_SIZE));
  if (out_min)
    *out_min = residual_min;
  if (out_max)
    *out_max = residual_max;

  if (residual_range < 1.0f || residual_rms < 0.5f)
    {
      memset (out_norm, 0, GOODIX_5E0A_FRAME_SIZE);
      return FALSE;
    }

  float gain = GOODIX_5E0A_BANDPASS_TARGET_RMS / residual_rms;
  for (guint i = 0; i < GOODIX_5E0A_FRAME_SIZE; i++)
    {
      int value = (int) roundf (GOODIX_5E0A_NORMALIZE_MIDPOINT + residual[i] * gain);
      out_norm[i] = (guint8) CLAMP (value, 0, 255);
    }
  return TRUE;
}
