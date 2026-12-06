// SPDX-License-Identifier: LGPL-2.1-or-later
#include <assert.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include "../../libfprint-driver/goodix-tls-flight.h"

static void
check (const unsigned char *input, int length, int capacity, bool hello, int expected)
{
  int pair[2];
  unsigned char output[64];
  struct timeval timeout = { .tv_usec = 100000 };
  assert (socketpair (AF_UNIX, SOCK_STREAM, 0, pair) == 0);
  assert (setsockopt (pair[0], SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) == 0);
  assert (write (pair[1], input, length) == length);
  assert (goodix_tls_read_all_records (pair[0], output, capacity, hello) == expected);
  if (expected > 0)
    assert (memcmp (output, input, expected) == 0);
  close (pair[0]);
  close (pair[1]);
}

int
main (void)
{
  /* The first message body and the HelloDone header both cross records. */
  const unsigned char hello[] = {22,3,3,0,5, 2,0,0,2,42,
                                 22,3,3,0,3, 43,14,0,
                                 22,3,3,0,2, 0,0};
  const unsigned char final[] = {20,3,3,0,1,1, 22,3,3,0,3,10,11,12};
  check (hello, sizeof hello, sizeof hello, true, sizeof hello);
  check (hello, 10, sizeof hello, true, -1);
  check (final, sizeof final, sizeof final, false, sizeof final);
  check (final, sizeof final, sizeof final - 1, false, -1);
  check (final, 8, sizeof final, false, -1);
  check (final, sizeof final - 1, sizeof final, false, -1);
  check (final, sizeof final, sizeof final, true, -1);
  return 0;
}
