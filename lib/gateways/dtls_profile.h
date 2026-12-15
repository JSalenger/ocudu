// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <openssl/ssl.h>
#include <string>
#include <vector>

namespace ocudu {

/// Cipher suites of the TLS profile, as per TS 33.210, Section 6.2: ECDHE key exchange with AES-GCM only.
constexpr const char* DTLS_PROFILE_CIPHER_LIST = "ECDHE-ECDSA-AES128-GCM-SHA256:ECDHE-ECDSA-AES256-GCM-SHA384:"
                                                 "ECDHE-RSA-AES128-GCM-SHA256:ECDHE-RSA-AES256-GCM-SHA384";
/// [Implementation-defined] DTLS 1.3 cipher suites: AES-GCM only, as in DTLS_PROFILE_CIPHER_LIST.
constexpr const char* DTLS_PROFILE_CIPHERSUITES = "TLS_AES_128_GCM_SHA256:TLS_AES_256_GCM_SHA384";

/// \brief Applies the TLS profile of TS 33.210, Section 6.2 to a DTLS context, and requires a peer certificate that
/// carries one of the given identities.
///
/// Sets DTLS 1.2 as the minimum version, restricts the cipher suites to DTLS_PROFILE_CIPHER_LIST (DTLS 1.2) and
/// DTLS_PROFILE_CIPHERSUITES (DTLS 1.3) and turns renegotiation off. Each identity is a DNS name or an IP address,
/// matched against the subjectAltName of the peer certificate and never against its subject. The context keeps a
/// pointer to peer_ids, which has to outlive it. Returns false if OpenSSL refuses a setting, or peer_ids is empty or
/// holds an empty identity or one with a leading dot.
bool apply_dtls_profile(SSL_CTX* ctx, const std::vector<std::string>& peer_ids);

} // namespace ocudu
