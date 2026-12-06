/* Goodix 5e0a image normalization equivalence. LGPL-2.1-or-later.
 * Copyright (C) 2026 The libfprint Goodix 5e0a contributors
 */
#include <glib.h>
#include <stdio.h>

/* The image header also includes USB registration declarations. These types
 * let the standalone test compile those unused declarations without libfprint. */
typedef struct _FpDevice FpDevice;
typedef struct
{
  guint16 vid;
  guint16 pid;
  guint64 driver_data;
} FpIdEntry;

#ifndef GOODIX_IMAGE_HEADER
#define GOODIX_IMAGE_HEADER "../../libfprint-driver/goodix5e0a-image.h"
#endif
#include GOODIX_IMAGE_HEADER

/* Scalar reference from 9a6a93e7d5607768b745bd4dc561a2928976d1a0. */
/* Mean over a (2r+1)x(2r+1) window, clipped at the frame edges. */
static void
scalar_box_mean (const float *in, float *out, int W, int H, int r)
{
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      {
        float sum = 0.0f;
        guint count = 0;
        for (int yy = MAX (0, y - r); yy <= MIN (H - 1, y + r); yy++)
          for (int xx = MAX (0, x - r); xx <= MIN (W - 1, x + r); xx++)
            {
              sum += in[yy * W + xx];
              count++;
            }
        out[y * W + x] = sum / count;
      }
}

static gboolean
scalar_normalize (const guint16 *pix, guint8 *out_norm,
                              float *out_min, float *out_max)
{
  if (!pix || !out_norm)
    return FALSE;

  const int W = GOODIX_5E0A_WIDTH, H = GOODIX_5E0A_HEIGHT;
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
  scalar_box_mean (raw, smooth, W, H, GOODIX_5E0A_BANDPASS_SMOOTH_RADIUS);
  scalar_box_mean (smooth, background, W, H, GOODIX_5E0A_BANDPASS_BACKGROUND_RADIUS);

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

static guint32
next_random (guint32 *state)
{
  *state ^= *state << 13;
  *state ^= *state >> 17;
  *state ^= *state << 5;
  return *state;
}

static void
assert_normalization_matches (const guint16 *pixels)
{
  guint8 reference[GOODIX_5E0A_FRAME_SIZE], actual[GOODIX_5E0A_FRAME_SIZE];
  float expected_min = G_MAXFLOAT, expected_max = -G_MAXFLOAT;
  float actual_min = G_MAXFLOAT, actual_max = -G_MAXFLOAT;

  memset (reference, 0xa5, sizeof (reference));
  memset (actual, 0xa5, sizeof (actual));
  gboolean expected_status = scalar_normalize (pixels, reference, &expected_min, &expected_max);
  gboolean actual_status = goodix5e0a_normalize_raw_frame (pixels, actual, &actual_min, &actual_max);
  g_assert_cmpint (actual_status, ==, expected_status);
  g_assert_cmpmem (actual, sizeof (actual), reference, sizeof (reference));
  g_assert_cmpmem (&actual_min, sizeof (actual_min), &expected_min, sizeof (expected_min));
  g_assert_cmpmem (&actual_max, sizeof (actual_max), &expected_max, sizeof (expected_max));
}

static void
test_clipped_windows (void)
{
  float samples[GOODIX_5E0A_FRAME_SIZE];
  float expected[GOODIX_5E0A_FRAME_SIZE], actual[GOODIX_5E0A_FRAME_SIZE];
  const int radii[] = { GOODIX_5E0A_BANDPASS_SMOOTH_RADIUS, GOODIX_5E0A_BANDPASS_BACKGROUND_RADIUS };
  guint32 state = 20261206;

  /* Fractional samples expose additions performed in a different order. */
  for (guint i = 0; i < G_N_ELEMENTS (samples); i++)
    samples[i] = (next_random (&state) & 4095) / 9.0f;

  for (guint i = 0; i < G_N_ELEMENTS (radii); i++)
    {
      scalar_box_mean (samples, expected, GOODIX_5E0A_WIDTH, GOODIX_5E0A_HEIGHT, radii[i]);
      goodix5e0a_box_mean (samples, actual, radii[i]);
      g_assert_cmpmem (actual, sizeof (actual), expected, sizeof (expected));
    }
}

static void
test_rejected_frames_and_corners (void)
{
  guint16 pixels[GOODIX_5E0A_FRAME_SIZE] = { 0 };
  const int corners[] = {
    0, GOODIX_5E0A_WIDTH - 1,
    GOODIX_5E0A_FRAME_SIZE - GOODIX_5E0A_WIDTH, GOODIX_5E0A_FRAME_SIZE - 1,
  };

  assert_normalization_matches (NULL);
  g_assert_false (goodix5e0a_normalize_raw_frame (pixels, NULL, NULL, NULL));
  assert_normalization_matches (pixels);

  for (guint i = 0; i < G_N_ELEMENTS (pixels); i++)
    pixels[i] = 30;
  for (guint i = 0; i < 63; i++)
    pixels[i] = 31;

  assert_normalization_matches (pixels);
  pixels[63] = 31;
  assert_normalization_matches (pixels);

  for (guint i = 0; i < G_N_ELEMENTS (pixels); i++)
    pixels[i] = 2048;
  assert_normalization_matches (pixels);

  for (guint i = 0; i < G_N_ELEMENTS (corners); i++)
    {
      pixels[corners[i]] = 4095;
      assert_normalization_matches (pixels);
      pixels[corners[i]] = 2048;
    }
}

static void
test_synthetic_corpus (void)
{
  guint16 pixels[GOODIX_5E0A_FRAME_SIZE];
  guint32 state = 20261206;

  for (guint frame = 0; frame < 4096; frame++)
    {
      for (guint i = 0; i < G_N_ELEMENTS (pixels); i++)
        {
          guint32 sample = next_random (&state);
          switch (frame % 8)
            {
            case 0:
              pixels[i] = sample & 4095;
              break;
            case 1:
              pixels[i] = 2048 + (sample & 3);
              break;
            case 2:
              pixels[i] = sample & 65535;
              break;
            case 3:
              pixels[i] = i % 2 == 0 ? 4095 : 31;
              break;
            case 4:
              pixels[i] = (i + frame) % 5 == 0 ? 4095 : 0;
              break;
            case 5:
              pixels[i] = i % GOODIX_5E0A_WIDTH + i / GOODIX_5E0A_WIDTH * 10;
              break;
            case 6:
              pixels[i] = 32 + (sample & 1);
              break;
            case 7:
              pixels[i] = (i + frame) % 11 == 0 ? sample & 4095 : sample & 31;
              break;
            }
        }
      assert_normalization_matches (pixels);
    }
}

typedef gboolean (*Normalize) (const guint16 *, guint8 *, float *, float *);

enum { BENCHMARK_FRAME_COUNT = 32, BENCHMARK_ITERATIONS = 1024 };
static volatile guint32 benchmark_checksum;

static double
measure_frame_time (Normalize normalize, const guint16 frames[][GOODIX_5E0A_FRAME_SIZE])
{
  guint8 output[GOODIX_5E0A_FRAME_SIZE];
  gint64 start = g_get_monotonic_time ();

  for (guint i = 0; i < BENCHMARK_ITERATIONS; i++)
    {
      normalize (frames[i % BENCHMARK_FRAME_COUNT], output, NULL, NULL);
      /* Keep the output observable with either normalizer inlined. */
      benchmark_checksum += output[i % G_N_ELEMENTS (output)];
    }
  return (g_get_monotonic_time () - start) / (double) BENCHMARK_ITERATIONS;
}

static void
run_benchmark (void)
{
  typedef guint16 Frame[GOODIX_5E0A_FRAME_SIZE];
  g_autofree Frame *frames = g_malloc_n (BENCHMARK_FRAME_COUNT, sizeof (Frame));
  guint32 state = 20261206;

  for (guint frame = 0; frame < BENCHMARK_FRAME_COUNT; frame++)
    for (guint i = 0; i < GOODIX_5E0A_FRAME_SIZE; i++)
      frames[frame][i] = next_random (&state) & 4095;

  puts ("scalar us/frame, candidate us/frame");
  for (guint pair = 0; pair < 7; pair++)
    {
      double scalar_us, candidate_us;

      if (pair % 2 == 0)
        {
          scalar_us = measure_frame_time (scalar_normalize, frames);
          candidate_us = measure_frame_time (goodix5e0a_normalize_raw_frame, frames);
        }
      else
        {
          candidate_us = measure_frame_time (goodix5e0a_normalize_raw_frame, frames);
          scalar_us = measure_frame_time (scalar_normalize, frames);
        }
      printf ("%.2f, %.2f\n", scalar_us, candidate_us);
    }
}

int
main (int argc, char **argv)
{
  if (argc == 2 && strcmp (argv[1], "--benchmark") == 0)
    {
      run_benchmark ();
      return 0;
    }

  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/goodix/bandpass/clipped-windows", test_clipped_windows);
  g_test_add_func ("/goodix/bandpass/rejected-frames-and-corners", test_rejected_frames_and_corners);
  g_test_add_func ("/goodix/bandpass/synthetic-corpus", test_synthetic_corpus);
  return g_test_run ();
}
