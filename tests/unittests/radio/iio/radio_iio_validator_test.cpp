// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Unit tests for the IIO radio configuration validator and the IIO device arguments parser.

#include "helpers/iio_helper_functions.h"
#include "iio_constants.h"
#include "ocudu/radio/radio_factory.h"
#include "fmt/ostream.h"
#include "gtest/gtest.h"

using namespace ocudu;

/// Formatter of the radio configuration, used to print the test parameters.
template <>
struct fmt::formatter<radio_configuration::radio> {
  /// Parses the format specification, which is empty.
  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  /// Formats the sampling rate and the device arguments of the radio configuration.
  template <typename FormatContext>
  auto format(const radio_configuration::radio& config, FormatContext& ctx) const
  {
    return format_to(ctx.out(), "sampling_rate={} args='{}'", config.sampling_rate_Hz, config.args);
  }
};

namespace {

/// Validator test case.
struct test_case_t {
  /// Builds the radio configuration under test.
  std::function<radio_configuration::radio()> get_config;
  /// Expected validator output. An empty message means that the configuration is valid.
  std::string message;

  /// Prints the radio configuration of the test case.
  friend std::ostream& operator<<(std::ostream& os, const test_case_t& test_case)
  {
    fmt::print(os, "{}", test_case.get_config());
    return os;
  }
};

/// Test fixture that creates the IIO radio factory once for the whole test suite.
class radio_iio_validator_fixture : public ::testing::TestWithParam<test_case_t>
{
protected:
  static void SetUpTestSuite()
  {
    if (factory) {
      return;
    }

    factory = create_radio_factory("iio");
    ASSERT_NE(factory, nullptr);
  }

  /// IIO radio factory shared by all the test cases.
  static inline std::unique_ptr<radio_factory> factory;
};

} // namespace

/// Local oscillator frequency common to all the channels.
static const radio_configuration::lo_frequency base_lo_frequency = {.center_frequency_Hz = 3.5e9,
                                                                    .lo_frequency_Hz     = 0.0};
/// Transmit channel of the base configuration.
static const radio_configuration::channel base_tx_channel = {.freq = base_lo_frequency, .gain_dB = 0.0, .args = ""};
/// Receive channel of the base configuration.
static const radio_configuration::channel base_rx_channel = {.freq = base_lo_frequency, .gain_dB = 0.0, .args = ""};

/// Transmit stream of the base configuration.
static const radio_configuration::stream base_tx_stream = {.channels = {base_tx_channel}, .args = ""};
/// Receive stream of the base configuration.
static const radio_configuration::stream base_rx_stream = {.channels = {base_rx_channel}, .args = ""};

/// \brief Minimal valid SISO configuration.
///
/// A single TX and RX stream, one channel each, a supported sampling rate, continuous TX, default OTW format and a
/// well-formed device arguments string with an accepted backend prefix.
static const radio_configuration::radio radio_base_config = {
    .clock            = radio_configuration::clock_sources{.sync  = radio_configuration::clock_sources::source::DEFAULT,
                                                           .clock = radio_configuration::clock_sources::source::DEFAULT},
    .tx_streams       = {base_tx_stream},
    .rx_streams       = {base_rx_stream},
    .sampling_rate_Hz = 1.92e6,
    .otw_format       = radio_configuration::over_the_wire_format::DEFAULT,
    .tx_mode          = radio_configuration::transmission_mode::continuous,
    .power_ramping_us = 0.0F,
    .args             = "backend=usb:,rfic_type=ad9361,tx_port0=A,rx_port0=A_BALANCED",
    .log_level        = ocudulog::basic_levels::none};

/// Validator test cases.
static const std::vector<test_case_t> radio_iio_validator_test_data = {
    // Valid minimal SISO configuration.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      return config;
                    },
                .message = ""},
    // Unequal TX and RX stream count.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.tx_streams.clear();
                      return config;
                    },
                .message = "iio: transmit and receive number of streams must be equal.\n"},
    // No streams configured.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.tx_streams.clear();
                      config.rx_streams.clear();
                      return config;
                    },
                .message = "iio: at least one transmit and one receive stream must be configured.\n"},
    // More streams than supported.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.tx_streams.push_back(base_tx_stream);
                      config.rx_streams.push_back(base_rx_stream);
                      return config;
                    },
                .message = fmt::format("iio: only {} TX/RX stream supported.\n", iio_nof_streams_supported)},
    // More TX channels than supported.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.tx_streams.front().channels.push_back(base_tx_channel);
                      return config;
                    },
                .message = fmt::format("iio: only {} TX channel(s) per stream is supported.\n",
                                       iio_nof_stream_channels_supported)},
    // More RX channels than supported.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.rx_streams.front().channels.push_back(base_rx_channel);
                      return config;
                    },
                .message = fmt::format("iio: only {} RX channel(s) per stream is supported.\n",
                                       iio_nof_stream_channels_supported)},
    // No channels in a stream.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.tx_streams.front().channels.clear();
                      return config;
                    },
                .message = "iio: at least one transmit channel must be configured.\n"},
    // No channels in a stream.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.rx_streams.front().channels.clear();
                      return config;
                    },
                .message = "iio: at least one receive channel must be configured.\n"},
    // Discontinuous TX mode is not supported.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.tx_mode                    = radio_configuration::transmission_mode::discontinuous;
                      return config;
                    },
                .message = "iio: only continuous TX mode is supported;\n"},
    // Empty device arguments are valid.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "";
                      return config;
                    },
                .message = ""},
    // Out-of-range indexed TX port: only channel index 0 is supported.
    test_case_t{
        .get_config =
            [] {
              radio_configuration::radio config = radio_base_config;
              config.args                       = "backend=usb:,tx_port1=A";
              return config;
            },
        .message = fmt::format(
            "iio: port index in key 'tx_port1' is out of range; up to {} channel(s) per stream are supported.\n",
            iio_nof_stream_channels_supported)},
    // Out-of-range indexed RX port: only channel index 0 is supported.
    test_case_t{
        .get_config =
            [] {
              radio_configuration::radio config = radio_base_config;
              config.args                       = "backend=usb:,rx_port1=A_BALANCED";
              return config;
            },
        .message = fmt::format(
            "iio: port index in key 'rx_port1' is out of range; up to {} channel(s) per stream are supported.\n",
            iio_nof_stream_channels_supported)},
    // Whitespace around the separating commas is not part of the values.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=local: ,rfic_type=ad9361 , tx_port0=A";
                      return config;
                    },
                .message = ""},
    // Valid boolean arguments.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=usb:,tx_align=off,rx_align=1,metrics=true";
                      return config;
                    },
                .message = ""},
    // Invalid boolean value for the receive block alignment.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=usb:,rx_align=no";
                      return config;
                    },
                .message =
                    "iio: invalid value 'no' for argument 'rx_align'; expected one of [1, true, on, 0, false, off].\n"},
    // Invalid boolean value for the metrics.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=usb:,metrics=yes";
                      return config;
                    },
                .message =
                    "iio: invalid value 'yes' for argument 'metrics'; expected one of [1, true, on, 0, false, off].\n"},
    // In-range indexed ports (index 0) are valid.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "tx_port0=A,rx_port0=A_BALANCED";
                      return config;
                    },
                .message = ""},
    // Backend prefix "local:" is accepted (must be an exact match).
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=local:";
                      return config;
                    },
                .message = ""},
    // Backend prefix "usb:" is accepted.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=usb:1.2.3";
                      return config;
                    },
                .message = ""},
    // Backend prefix "ip:" is accepted.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=ip:192.168.2.1";
                      return config;
                    },
                .message = ""},
    // Backend prefix "serial:" is accepted.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=serial:/dev/ttyUSB0";
                      return config;
                    },
                .message = ""},
    // Backend prefix "xml:" is accepted.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=xml:/tmp/dev.xml";
                      return config;
                    },
                .message = ""},
    // Unknown backend prefix is rejected.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=pcie:0000";
                      return config;
                    },
                .message =
                    "iio: backend 'pcie:0000' is not supported; expected one of [local:, usb:, ip:, xml:, serial:].\n"},
    // Arguments with spaces after comma are accepted.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "rfic_type=ad9361, backend=ip:192.168.2.1";
                      return config;
                    },
                .message = ""},
    // Unsupported RFIC type is rejected.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=usb:,rfic_type=ad9364";
                      return config;
                    },
                .message = "iio: RFIC type 'ad9364' is not supported.\n"},
    // The last occurrence of a repeated key is validated, as it is the one the device uses.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "rfic_type=ad9361,rfic_type=ad9364";
                      return config;
                    },
                .message = "iio: RFIC type 'ad9364' is not supported.\n"},
    // A key ending in "backend" is not taken as the backend selector.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "xbackend=pcie:0000";
                      return config;
                    },
                .message = ""},
    // Malformed arguments: key without a value.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend";
                      return config;
                    },
                .message = "iio: arguments 'backend' format is invalid.\n"},
    // Malformed arguments: trailing comma.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "backend=usb:,";
                      return config;
                    },
                .message = "iio: arguments 'backend=usb:,' format is invalid.\n"},
    // Malformed arguments: illegal value character.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.args                       = "rfic_type=ad9361!";
                      return config;
                    },
                .message = "iio: arguments 'rfic_type=ad9361!' format is invalid.\n"},
    // Unsupported over-the-wire format.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.otw_format                 = radio_configuration::over_the_wire_format::SC12;
                      return config;
                    },
                .message = "iio: only DEFAULT and SC16 over-the-wire formats are supported.\n"},
    // SC16 over-the-wire format is accepted.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.otw_format                 = radio_configuration::over_the_wire_format::SC16;
                      return config;
                    },
                .message = ""},
    // Power ramping is not supported.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.power_ramping_us           = 1.0F;
                      return config;
                    },
                .message = "iio: power ramping is not supported.\n"},
    // Malformed sampling rate (zero is not normal).
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.sampling_rate_Hz           = 0.0;
                      return config;
                    },
                .message = "iio: malformed sampling rate '0 Hz' provided.\n"},
    // Sampling rate exceeding the maximum supported one.
    test_case_t{.get_config =
                    [] {
                      radio_configuration::radio config = radio_base_config;
                      config.sampling_rate_Hz           = 100e6;
                      return config;
                    },
                .message = "iio: sampling rate '100000000 Hz' exceeds the maximum supported one '61440000 Hz'.\n"},
};

TEST_P(radio_iio_validator_fixture, radio_iio_validator_test)
{
  ASSERT_NE(factory, nullptr);

  const test_case_t& param = GetParam();

  // Create configuration.
  radio_configuration::radio config = param.get_config();

  // Redirect stdout to buffer.
  ::testing::internal::CaptureStdout();

  // Determine whether the configuration is valid.
  bool        is_valid = factory->get_configuration_validator().is_configuration_valid(config);
  std::string output   = ::testing::internal::GetCapturedStdout();

  // Asserts the validity of the configuration.
  ASSERT_EQ(param.message.empty(), is_valid);

  // Asserts the contents of the standard output.
  ASSERT_EQ(output, param.message);

  // Unlike software-only radios, the IIO backend opens real hardware on create(); the validator is exercised in
  // isolation, so the session is not created here.
}

TEST(radio_iio_args_test, parses_metrics_argument)
{
  ocudulog::basic_logger& logger = ocudulog::fetch_basic_logger("TEST", false);

  ASSERT_FALSE(parse_iio_args("backend=local:", logger).enable_metrics);
  ASSERT_TRUE(parse_iio_args("backend=local:,metrics=1", logger).enable_metrics);
  ASSERT_TRUE(parse_iio_args("metrics=true", logger).enable_metrics);
  ASSERT_TRUE(parse_iio_args("metrics=on", logger).enable_metrics);
  ASSERT_FALSE(parse_iio_args("metrics=0", logger).enable_metrics);
  ASSERT_FALSE(parse_iio_args("metrics=off", logger).enable_metrics);
  ASSERT_FALSE(parse_iio_args("metrics=maybe", logger).enable_metrics);
}

TEST(radio_iio_args_test, parses_streaming_options)
{
  ocudulog::basic_logger& logger = ocudulog::fetch_basic_logger("TEST", false);

  iio_args_t defaults = parse_iio_args("backend=local:", logger);
  ASSERT_TRUE(defaults.enable_tx_block_alignment);
  ASSERT_TRUE(defaults.enable_rx_block_alignment);

  iio_args_t disabled = parse_iio_args("backend=local:, tx_align=off, rx_align=0", logger);
  ASSERT_FALSE(disabled.enable_tx_block_alignment);
  ASSERT_FALSE(disabled.enable_rx_block_alignment);
}

// Creates test suite that combines all possible parameters.
INSTANTIATE_TEST_SUITE_P(radio_iio_validator_test,
                         radio_iio_validator_fixture,
                         ::testing::ValuesIn(radio_iio_validator_test_data));
