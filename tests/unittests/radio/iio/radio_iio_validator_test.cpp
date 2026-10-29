// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "helpers/iio_helper_functions.h"
#include "iio_constants.h"
#include "ocudu/radio/radio_factory.h"
#include "fmt/ostream.h"
#include "gtest/gtest.h"

using namespace ocudu;

namespace fmt {

template <>
struct formatter<ocudu::radio_configuration::radio> {
  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const ocudu::radio_configuration::radio& config, FormatContext& ctx) const
  {
    return fmt::format_to(ctx.out(), "sampling_rate={} args='{}'", config.sampling_rate_Hz, config.args);
  }
};
} // namespace fmt

namespace {

const radio_configuration::lo_frequency base_lo_frequency = {3.5e9, 0.0};
const radio_configuration::channel      base_tx_channel   = {base_lo_frequency, 0.0, ""};
const radio_configuration::channel      base_rx_channel   = {base_lo_frequency, 0.0, ""};

const radio_configuration::stream base_tx_stream = {{base_tx_channel}, ""};
const radio_configuration::stream base_rx_stream = {{base_rx_channel}, ""};

// Minimal valid SISO configuration: a single TX and RX stream, one channel each, a supported sampling rate, continuous
// TX, default OTW format and a well-formed device arguments string with an accepted backend prefix.
const radio_configuration::radio radio_base_config = {
    {radio_configuration::clock_sources::source::DEFAULT, radio_configuration::clock_sources::source::DEFAULT},
    {base_tx_stream},
    {base_rx_stream},
    1.92e6,
    radio_configuration::over_the_wire_format::DEFAULT,
    radio_configuration::transmission_mode::continuous,
    0.0F,
    "backend=usb:,rfic_type=ad9361,tx_port0=A,rx_port0=A_BALANCED",
    ocudulog::basic_levels::none};

struct test_case_t {
  std::function<radio_configuration::radio()> get_config;
  std::string                                 message;
};

std::ostream& operator<<(std::ostream& os, const test_case_t& test_case)
{
  fmt::print(os, "{}", test_case.get_config());
  return os;
}

const std::vector<test_case_t> radio_iio_validator_test_data = {
    // Valid minimal SISO configuration.
    {[] {
       radio_configuration::radio config = radio_base_config;
       return config;
     },
     ""},
    // Unequal TX and RX stream count.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.tx_streams.clear();
       return config;
     },
     "iio: transmit and receive number of streams must be equal.\n"},
    // No streams configured.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.tx_streams.clear();
       config.rx_streams.clear();
       return config;
     },
     "iio: at least one transmit and one receive stream must be configured.\n"},
    // More streams than supported.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.tx_streams.push_back(base_tx_stream);
       config.rx_streams.push_back(base_rx_stream);
       return config;
     },
     fmt::format("iio: only {} TX/RX stream supported.\n", iio_nof_streams_supported)},
    // More TX channels than supported.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.tx_streams.front().channels.push_back(base_tx_channel);
       return config;
     },
     fmt::format("iio: only {} TX channel(s) per stream is supported.\n", iio_nof_stream_channels_supported)},
    // More RX channels than supported.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.rx_streams.front().channels.push_back(base_rx_channel);
       return config;
     },
     fmt::format("iio: only {} RX channel(s) per stream is supported.\n", iio_nof_stream_channels_supported)},
    // No channels in a stream.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.tx_streams.front().channels.clear();
       return config;
     },
     "iio: at least one transmit channel must be configured.\n"},
    // No channels in a stream.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.rx_streams.front().channels.clear();
       return config;
     },
     "iio: at least one receive channel must be configured.\n"},
    // Discontinuous TX mode is not supported.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.tx_mode                    = radio_configuration::transmission_mode::discontinuous;
       return config;
     },
     "iio: only continuous TX mode is supported;\n"},
    // Empty device arguments are valid.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "";
       return config;
     },
     ""},
    // Out-of-range indexed TX port: only channel index 0 is supported. Key regression.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=usb:,tx_port1=A";
       return config;
     },
     fmt::format("iio: port index in key 'tx_port1' is out of range; up to {} channel(s) per stream are supported.\n",
                 iio_nof_stream_channels_supported)},
    // Out-of-range indexed RX port: only channel index 0 is supported. Key regression.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=usb:,rx_port1=A_BALANCED";
       return config;
     },
     fmt::format("iio: port index in key 'rx_port1' is out of range; up to {} channel(s) per stream are supported.\n",
                 iio_nof_stream_channels_supported)},
    // In-range indexed ports (index 0) are valid.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "tx_port0=A,rx_port0=A_BALANCED";
       return config;
     },
     ""},
    // Backend prefix "local:" is accepted (must be an exact match).
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=local:";
       return config;
     },
     ""},
    // Metrics argument is accepted.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=local:,metrics=1";
       return config;
     },
     ""},
    // Backend prefix "usb:" is accepted.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=usb:1.2.3";
       return config;
     },
     ""},
    // Backend prefix "ip:" is accepted.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=ip:192.168.2.1";
       return config;
     },
     ""},
    // Backend prefix "serial:" is accepted.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=serial:/dev/ttyUSB0";
       return config;
     },
     ""},
    // Backend prefix "xml:" is accepted.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=xml:/tmp/dev.xml";
       return config;
     },
     ""},
    // Unknown backend prefix is rejected.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=pcie:0000";
       return config;
     },
     "iio: backend 'pcie:0000' is not supported; expected one of [local:, usb:, ip:, xml:, serial:].\n"},
    // Arguments with spaces after comma are accepted.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "rfic_type=ad9361, backend=ip:192.168.2.1";
       return config;
     },
     ""},
    // Malformed arguments: key without a value.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend";
       return config;
     },
     "iio: arguments 'backend' format is invalid.\n"},
    // Malformed arguments: trailing comma.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "backend=usb:,";
       return config;
     },
     "iio: arguments 'backend=usb:,' format is invalid.\n"},
    // Malformed arguments: illegal value character.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.args                       = "rfic_type=ad9361!";
       return config;
     },
     "iio: arguments 'rfic_type=ad9361!' format is invalid.\n"},
    // Unsupported over-the-wire format.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.otw_format                 = radio_configuration::over_the_wire_format::SC12;
       return config;
     },
     "iio: only DEFAULT and SC16 over-the-wire formats are supported.\n"},
    // SC16 over-the-wire format is accepted.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.otw_format                 = radio_configuration::over_the_wire_format::SC16;
       return config;
     },
     ""},
    // Power ramping is not supported.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.power_ramping_us           = 1.0F;
       return config;
     },
     "iio: power ramping is not supported.\n"},
    // Malformed sampling rate (zero is not normal).
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.sampling_rate_Hz           = 0.0;
       return config;
     },
     "iio: malformed sampling rate '0 Hz' provided.\n"},
    // Sampling rate exceeding the maximum supported one.
    {[] {
       radio_configuration::radio config = radio_base_config;
       config.sampling_rate_Hz           = 100e6;
       return config;
     },
     "iio: sampling rate '100000000 Hz' exceeds the maximum supported one '61440000 Hz'.\n"},
};

class RadioIIOValidatorFixture : public ::testing::TestWithParam<test_case_t>
{
protected:
  static std::unique_ptr<radio_factory> factory;

  static void SetUpTestSuite()
  {
    if (factory) {
      return;
    }

    factory = create_radio_factory("iio");
    ASSERT_NE(factory, nullptr);
  }
};

std::unique_ptr<radio_factory> RadioIIOValidatorFixture::factory = nullptr;

TEST_P(RadioIIOValidatorFixture, RadioIioValidatorTest)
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

TEST(RadioIIOArgsTest, ParsesMetricsArgument)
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

TEST(RadioIIOArgsTest, ParsesStreamingOptions)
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
INSTANTIATE_TEST_SUITE_P(RadioIIOValidatorTest,
                         RadioIIOValidatorFixture,
                         ::testing::ValuesIn(radio_iio_validator_test_data));

} // namespace
