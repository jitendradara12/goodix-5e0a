// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

#include <errno.h>
#include <poll.h>
#include <stdbool.h>
#include <unistd.h>

static bool
goodix_tls_read_exact (int fd, unsigned char *buf, int length)
{
  while (length > 0)
    {
      ssize_t count = read (fd, buf, length);
      if (count < 0 && errno == EINTR)
        continue;
      if (count <= 0)
        return false;
      buf += count;
      length -= count;
    }
  return true;
}

/* On the first TLS 1.2 flight the worker is still running. Follow handshake
 * message boundaries through record fragmentation up to ServerHelloDone.
 * On the final flight SSL_accept has returned and all output is buffered. */
static int
goodix_tls_read_all_records (int fd, unsigned char *buf, int capacity, bool hello)
{
  int total = 0;
  unsigned char header[4];
  int header_size = 0, remaining = 0;

  for (;;)
    {
      unsigned char *record = buf + total;
      if (capacity - total < 5 || !goodix_tls_read_exact (fd, record, 5))
        return -1;
      int length = (record[3] << 8) | record[4];
      total += 5;
      if (length > capacity - total || !goodix_tls_read_exact (fd, buf + total, length))
        return -1;
      total += length;

      if (hello)
        {
          if (record[0] != 22) /* handshake */
            return -1;
          for (int i = 0; i < length; i++)
            {
              if (remaining > 0)
                {
                  remaining--;
                  continue;
                }
              header[header_size++] = record[5 + i];
              if (header_size == 4)
                {
                  remaining = (header[1] << 16) | (header[2] << 8) | header[3];
                  header_size = 0;
                  if (header[0] == 14) /* ServerHelloDone */
                    return remaining == 0 && i + 1 == length ? total : -1;
                }
            }
        }
      else
        {
          struct pollfd pfd = { .fd = fd, .events = POLLIN };
          int ready;
          do
            ready = poll (&pfd, 1, 0);
          while (ready < 0 && errno == EINTR);
          if (ready == 0)
            return total;
          if (ready < 0 || !(pfd.revents & POLLIN))
            return -1;
        }
    }
}
