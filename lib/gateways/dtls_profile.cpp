// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "dtls_profile.h"
#include <algorithm>
#include <openssl/x509v3.h>

using namespace ocudu;

/// Returns the SSL_CTX ex_data index that holds the expected peer identities.
static int peer_ids_index()
{
  static const int index = SSL_CTX_get_ex_new_index(0, nullptr, nullptr, nullptr, nullptr);
  return index;
}

/// Checks that the peer certificate carries one of the expected identities in its subjectAltName.
static int verify_peer_identity(int preverify_ok, X509_STORE_CTX* store)
{
  // The chain is checked by OpenSSL; only the peer's own certificate carries its identity.
  if (preverify_ok != 1 || X509_STORE_CTX_get_error_depth(store) != 0) {
    return preverify_ok;
  }

  auto* ssl = static_cast<SSL*>(X509_STORE_CTX_get_ex_data(store, SSL_get_ex_data_X509_STORE_CTX_idx()));
  if (ssl == nullptr) {
    return 0;
  }
  const auto* peer_ids =
      static_cast<const std::vector<std::string>*>(SSL_CTX_get_ex_data(SSL_get_SSL_CTX(ssl), peer_ids_index()));
  X509* cert = X509_STORE_CTX_get_current_cert(store);
  if (peer_ids == nullptr || cert == nullptr) {
    return 0;
  }

  // The subject's CN is never used as an identity: a CA may put anything there.
  const unsigned host_flags = X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS | X509_CHECK_FLAG_NEVER_CHECK_SUBJECT;
  for (const std::string& id : *peer_ids) {
    // An IP address identity matches only an IP address SAN. X509_check_ip_asc() returns -2 for a DNS name.
    const int ip_match = X509_check_ip_asc(cert, id.c_str(), 0);
    if (ip_match == 1 || (ip_match == -2 && X509_check_host(cert, id.c_str(), id.size(), host_flags, nullptr) == 1)) {
      return 1;
    }
  }
  X509_STORE_CTX_set_error(store, X509_V_ERR_HOSTNAME_MISMATCH);
  return 0;
}

bool ocudu::apply_dtls_profile(SSL_CTX* ctx, const std::vector<std::string>& peer_ids)
{
  // OpenSSL matches an identity with a leading dot against any subdomain, so it would accept other peers.
  if (ctx == nullptr || peer_ids.empty() ||
      std::any_of(peer_ids.begin(), peer_ids.end(), [](const std::string& id) { return id.empty() || id[0] == '.'; })) {
    return false;
  }

  // As per TS 33.210, Section 6.2, TLS 1.2 is the oldest version allowed; DTLS 1.2 is its datagram variant.
  if (SSL_CTX_set_min_proto_version(ctx, DTLS1_2_VERSION) != 1) {
    return false;
  }
  if (SSL_CTX_set_cipher_list(ctx, DTLS_PROFILE_CIPHER_LIST) != 1 ||
      SSL_CTX_set_ciphersuites(ctx, DTLS_PROFILE_CIPHERSUITES) != 1) {
    return false;
  }
  // As per TS 33.210, Section 6.2, renegotiation is not supported.
  SSL_CTX_set_options(ctx, SSL_OP_NO_RENEGOTIATION);

  if (SSL_CTX_set_ex_data(ctx, peer_ids_index(), const_cast<std::vector<std::string>*>(&peer_ids)) != 1) {
    return false;
  }
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, verify_peer_identity);
  return true;
}
