// SPDX-License-Identifier: LGPL-2.1-or-later
/* Drive the real handshake SSM with an OpenSSL client using a different PSK.
 * Intercept outbound packs at the USB boundary, and deliver the client's TLS
 * records through the callbacks normally completed by the USB receive loop. */
#define goodix_encode_pack capture_outbound_pack
#include "libfprint/drivers/goodixtls/goodix.c"
#undef goodix_encode_pack
#include "drivers/goodixtls/goodix5xx.h"

GType fpi_device_goodixtls5e0a_get_type (void);

static BIO *from_driver;
static guint requests, established, server_flights, failures;

void
capture_outbound_pack (guint8 flags, guint8 *payload, guint16 length,
                       gboolean pad, guint8 **encoded, guint32 *encoded_len)
{
  if (flags == GOODIX_FLAGS_TLS)
    {
      server_flights++;
      g_assert_cmpint (BIO_write (from_driver, payload, length), ==, length);
    }
  else
    {
      g_assert_cmpuint (flags, ==, GOODIX_FLAGS_MSG_PROTOCOL);
      g_assert_cmpuint (length, >=, sizeof (GoodixProtocol));
      guint8 cmd = ((GoodixProtocol *) payload)->cmd;
      if (cmd == GOODIX_CMD_REQUEST_TLS_CONNECTION)
        requests++;
      else if (cmd == GOODIX_CMD_TLS_SUCCESSFULLY_ESTABLISHED)
        established++;
      else
        g_assert_not_reached ();
    }

  /* goodix_send_data owns this buffer. A zero length skips USB submission. */
  *encoded = g_malloc (1);
  *encoded_len = 0;
}

static unsigned int
client_psk (SSL *ssl, const char *hint, char *identity, unsigned int identity_size,
            unsigned char *psk, unsigned int psk_size)
{
  g_assert_cmpuint (identity_size, >=, sizeof ("fixture"));
  g_assert_cmpuint (psk_size, >=, 32);
  memcpy (identity, "fixture", sizeof ("fixture"));
  memset (psk, 0x42, 32);
  return 32;
}

static void
on_complete (FpDevice *dev, gpointer data, GError *error)
{
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==, "TLS server rejected the handshake");
  g_error_free (error);
  failures++;
}

static void
deliver_client_record (FpDevice *dev, BIO *out, guint8 expected_type)
{
  guint8 record[4096];
  g_assert_cmpint (BIO_read (out, record, 5), ==, 5);
  g_assert_cmpuint (record[0], ==, expected_type);
  unsigned int length = (record[3] << 8) | record[4];
  g_assert_cmpuint (length, <=, sizeof (record) - 5);
  g_assert_cmpint (BIO_read (out, record + 5, length), ==, length);
  goodix_receive_done (dev, record, 5 + length, NULL);
}

int
main (void)
{
  static const guint8 server_psk[32] = { 0x21 };
  GType type = fpi_device_goodixtls5e0a_get_type ();
  FpDeviceClass *klass = g_type_class_ref (type);
  klass->type = FP_DEVICE_TYPE_VIRTUAL;
  FpiDeviceGoodixTls5xxClass *sensor = FPI_DEVICE_GOODIXTLS5XX_CLASS (klass);
  sensor->psk = server_psk;
  sensor->psk_len = sizeof (server_psk);
  g_autoptr(FpDevice) dev = g_object_new (type, NULL);
  g_type_class_unref (klass);

  SSL_CTX *ctx = SSL_CTX_new (TLS_client_method ());
  g_assert_nonnull (ctx);
  g_assert_cmpint (SSL_CTX_set_max_proto_version (ctx, TLS1_2_VERSION), ==, 1);
  g_assert_cmpint (SSL_CTX_set_cipher_list (ctx, "PSK-AES128-CBC-SHA256:@SECLEVEL=1"), ==, 1);
  SSL_CTX_set_psk_client_callback (ctx, client_psk);
  SSL *client = SSL_new (ctx);
  g_assert_nonnull (client);
  from_driver = BIO_new (BIO_s_mem ());
  BIO *to_driver = BIO_new (BIO_s_mem ());
  g_assert_nonnull (from_driver);
  g_assert_nonnull (to_driver);
  SSL_set_bio (client, from_driver, to_driver);

  goodix_tls_init (dev, on_complete, NULL);
  g_assert_cmpuint (requests, ==, 1);
  int ret = SSL_connect (client);
  g_assert_cmpint (SSL_get_error (client, ret), ==, SSL_ERROR_WANT_READ);
  deliver_client_record (dev, to_driver, SSL3_RT_HANDSHAKE); /* ClientHello */
  g_assert_cmpuint (server_flights, ==, 1);

  ret = SSL_connect (client);
  g_assert_cmpint (SSL_get_error (client, ret), ==, SSL_ERROR_WANT_READ);
  deliver_client_record (dev, to_driver, SSL3_RT_HANDSHAKE); /* ClientKeyExchange */
  deliver_client_record (dev, to_driver, SSL3_RT_CHANGE_CIPHER_SPEC);
  g_assert_cmpuint (failures, ==, 0);
  deliver_client_record (dev, to_driver, SSL3_RT_HANDSHAKE); /* Finished */

  g_assert_cmpuint (established, ==, 0);
  g_assert_cmpuint (server_flights, ==, 1);
  g_assert_cmpuint (failures, ==, 1);
  g_assert_true (goodix_shutdown_tls (dev, NULL));
  g_assert_cmpuint (failures, ==, 1);
  SSL_free (client);
  SSL_CTX_free (ctx);
  return 0;
}
