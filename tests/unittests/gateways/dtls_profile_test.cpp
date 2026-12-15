// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "lib/gateways/dtls_profile.h"
#include <gtest/gtest.h>
#include <memory>
#include <string>

using namespace ocudu;

namespace {

struct ssl_ctx_deleter {
  void operator()(SSL_CTX* ctx) const { SSL_CTX_free(ctx); }
};
struct ssl_deleter {
  void operator()(SSL* ssl) const { SSL_free(ssl); }
};
using ssl_ctx_ptr = std::unique_ptr<SSL_CTX, ssl_ctx_deleter>;
using ssl_ptr     = std::unique_ptr<SSL, ssl_deleter>;

std::string cert_path(const std::string& file)
{
  return std::string(TEST_CERT_DIR) + "/" + file;
}

/// Returns a DTLS context that presents the named test certificate and trusts the test CA. Security level 0 lets it
/// offer the versions and suites the profile has to refuse.
ssl_ctx_ptr make_ctx(const std::string& name)
{
  ssl_ctx_ptr ctx(SSL_CTX_new(DTLS_method()));
  EXPECT_NE(ctx, nullptr);
  SSL_CTX_set_security_level(ctx.get(), 0);
  EXPECT_EQ(SSL_CTX_use_certificate_file(ctx.get(), cert_path(name + ".crt").c_str(), SSL_FILETYPE_PEM), 1);
  EXPECT_EQ(SSL_CTX_use_PrivateKey_file(ctx.get(), cert_path(name + ".key").c_str(), SSL_FILETYPE_PEM), 1);
  EXPECT_EQ(SSL_CTX_load_verify_locations(ctx.get(), cert_path("ca.crt").c_str(), nullptr), 1);
  SSL_CTX_set_verify(ctx.get(), SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, nullptr);
  return ctx;
}

/// Advances one end of the handshake. Returns false once that end has failed.
bool handshake_step(SSL* ssl, bool& done)
{
  if (done) {
    return true;
  }
  int ret = SSL_do_handshake(ssl);
  if (ret == 1) {
    done = true;
    return true;
  }
  int err = SSL_get_error(ssl, ret);
  return err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE;
}

/// Runs a DTLS handshake between the two contexts over an in-memory datagram pair. Returns true if both ends complete
/// it.
bool handshake(SSL_CTX* server_ctx, SSL_CTX* client_ctx)
{
  BIO* server_bio = nullptr;
  BIO* client_bio = nullptr;
  if (BIO_new_bio_dgram_pair(&server_bio, 0, &client_bio, 0) != 1) {
    return false;
  }
  ssl_ptr server(SSL_new(server_ctx));
  ssl_ptr client(SSL_new(client_ctx));
  SSL_set_bio(server.get(), server_bio, server_bio);
  SSL_set_bio(client.get(), client_bio, client_bio);
  SSL_set_accept_state(server.get());
  SSL_set_connect_state(client.get());

  bool server_done = false;
  bool client_done = false;
  for (unsigned i = 0; i != 50 && !(server_done && client_done); ++i) {
    if (!handshake_step(client.get(), client_done) || !handshake_step(server.get(), server_done)) {
      return false;
    }
  }
  return server_done && client_done;
}

class dtls_profile_test : public ::testing::Test
{
protected:
  std::vector<std::string> server_expects{"link21"};
  std::vector<std::string> client_expects{"link12"};
  ssl_ctx_ptr              server = make_ctx("link12");
  ssl_ctx_ptr              client = make_ctx("link21");
};

} // namespace

TEST_F(dtls_profile_test, peers_with_the_expected_identities_complete_the_handshake)
{
  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_TRUE(apply_dtls_profile(client.get(), client_expects));
  ASSERT_TRUE(handshake(server.get(), client.get()));
}

TEST_F(dtls_profile_test, an_ip_address_identity_matches_an_ip_subject_alt_name)
{
  server_expects = {"127.0.0.1"};
  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_TRUE(apply_dtls_profile(client.get(), client_expects));
  ASSERT_TRUE(handshake(server.get(), client.get()));
}

TEST_F(dtls_profile_test, server_rejects_a_client_certificate_with_another_identity)
{
  server_expects = {"link13"};
  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_TRUE(apply_dtls_profile(client.get(), client_expects));
  ASSERT_FALSE(handshake(server.get(), client.get()));
}

TEST_F(dtls_profile_test, an_ip_address_identity_does_not_match_a_dns_subject_alt_name)
{
  server_expects = {"127.0.0.2"};
  client         = make_ctx("link_dns_ip");
  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_TRUE(apply_dtls_profile(client.get(), client_expects));
  ASSERT_FALSE(handshake(server.get(), client.get()));
}

TEST_F(dtls_profile_test, client_rejects_a_server_certificate_with_another_identity)
{
  client_expects = {"link13", "10.0.0.1"};
  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_TRUE(apply_dtls_profile(client.get(), client_expects));
  ASSERT_FALSE(handshake(server.get(), client.get()));
}

TEST_F(dtls_profile_test, server_rejects_a_client_that_offers_only_dtls_1_0)
{
  ASSERT_EQ(SSL_CTX_set_max_proto_version(client.get(), DTLS1_VERSION), 1);
  // Without the profile the same client completes the handshake, so the profile is what refuses it.
  ASSERT_TRUE(handshake(make_ctx("link12").get(), client.get()));

  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_FALSE(handshake(server.get(), client.get()));
}

TEST_F(dtls_profile_test, server_rejects_a_client_that_offers_only_cbc_suites)
{
  // These suites exist only up to DTLS 1.2.
  ASSERT_EQ(SSL_CTX_set_max_proto_version(client.get(), DTLS1_2_VERSION), 1);
  ASSERT_EQ(SSL_CTX_set_cipher_list(client.get(), "ECDHE-RSA-AES128-SHA:ECDHE-RSA-AES256-SHA384"), 1);
  ASSERT_TRUE(handshake(make_ctx("link12").get(), client.get()));

  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_FALSE(handshake(server.get(), client.get()));
}

TEST_F(dtls_profile_test, server_rejects_a_client_that_offers_only_non_ecdhe_suites)
{
  ASSERT_EQ(SSL_CTX_set_max_proto_version(client.get(), DTLS1_2_VERSION), 1);
  ASSERT_EQ(SSL_CTX_set_cipher_list(client.get(), "AES128-GCM-SHA256:DHE-RSA-AES128-GCM-SHA256"), 1);
  ASSERT_TRUE(handshake(make_ctx("link12").get(), client.get()));

  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_FALSE(handshake(server.get(), client.get()));
}

#ifdef DTLS1_3_VERSION
TEST_F(dtls_profile_test, server_rejects_a_dtls_1_3_client_that_offers_only_chacha20)
{
  ASSERT_EQ(SSL_CTX_set_min_proto_version(client.get(), DTLS1_3_VERSION), 1);
  ASSERT_EQ(SSL_CTX_set_ciphersuites(client.get(), "TLS_CHACHA20_POLY1305_SHA256"), 1);
  ASSERT_TRUE(handshake(make_ctx("link12").get(), client.get()));

  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_FALSE(handshake(server.get(), client.get()));
}
#endif

TEST_F(dtls_profile_test, profile_turns_renegotiation_off)
{
  ASSERT_TRUE(apply_dtls_profile(server.get(), server_expects));
  ASSERT_NE(SSL_CTX_get_options(server.get()) & SSL_OP_NO_RENEGOTIATION, 0U);
}

TEST_F(dtls_profile_test, profile_needs_an_expected_peer_identity)
{
  std::vector<std::string> none;
  ASSERT_FALSE(apply_dtls_profile(server.get(), none));
}

TEST_F(dtls_profile_test, profile_refuses_an_identity_with_a_leading_dot)
{
  std::vector<std::string> subdomains{".link21"};
  ASSERT_FALSE(apply_dtls_profile(server.get(), subdomains));
}
