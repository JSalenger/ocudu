// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/services/remote_control/remote_control_appconfig.h"
#include "apps/services/remote_control/remote_server.h"
#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace ocudu;
using namespace app_services;

namespace {

/// Returns a loopback TCP port that is free at the time of the call.
uint16_t get_free_loopback_port()
{
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  EXPECT_GE(fd, 0);

  sockaddr_in addr     = {};
  addr.sin_family      = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port        = 0;
  EXPECT_EQ(::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)), 0);

  socklen_t len = sizeof(addr);
  EXPECT_EQ(::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len), 0);
  ::close(fd);

  return ntohs(addr.sin_port);
}

/// Returns an enabled remote control configuration with metrics subscription.
remote_control_appconfig make_config(std::string bind_addr, uint16_t port)
{
  remote_control_appconfig cfg;
  cfg.enabled                     = true;
  cfg.bind_addr                   = std::move(bind_addr);
  cfg.port                        = port;
  cfg.enable_metrics_subscription = true;
  return cfg;
}

} // namespace

TEST(remote_server_test, start_succeeds_on_loopback)
{
  std::unique_ptr<remote_server> server = create_remote_server(make_config("127.0.0.1", get_free_loopback_port()));
  ASSERT_NE(server, nullptr);

  ASSERT_TRUE(server->get_operation_controller().start());
  server->get_metrics_gateway()->send("{}");
  server->get_operation_controller().reject_commands();
  server->get_operation_controller().stop();
}

TEST(remote_server_test, start_fails_on_address_not_on_host)
{
  // 192.0.2.1 belongs to TEST-NET-1 (RFC 5737), so no host interface holds it.
  std::unique_ptr<remote_server> server = create_remote_server(make_config("192.0.2.1", get_free_loopback_port()));
  ASSERT_NE(server, nullptr);

  ASSERT_FALSE(server->get_operation_controller().start());

  // None of these reach the server loop, which does not exist after a failed start.
  server->get_metrics_gateway()->send("{}");
  server->get_operation_controller().reject_commands();
  server->get_operation_controller().stop();
}

TEST(remote_server_test, start_fails_on_port_held_by_another_server)
{
  uint16_t                       port  = get_free_loopback_port();
  std::unique_ptr<remote_server> first = create_remote_server(make_config("127.0.0.1", port));
  ASSERT_TRUE(first->get_operation_controller().start());

  std::unique_ptr<remote_server> second = create_remote_server(make_config("127.0.0.1", port));
  ASSERT_FALSE(second->get_operation_controller().start());

  first->get_operation_controller().stop();
}

TEST(remote_server_test, disabled_config_creates_no_server)
{
  remote_control_appconfig cfg = make_config("127.0.0.1", get_free_loopback_port());
  cfg.enabled                  = false;
  ASSERT_EQ(create_remote_server(cfg), nullptr);
}
