// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_config_soapy_validator.h"
#include "radio_soapy_args.h"
#include "radio_soapy_time.h"
#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/gateways/baseband/baseband_gateway_transmitter.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_dynamic.h"
#include "ocudu/radio/capabilities/radio_rx_gain_control.h"
#include "ocudu/radio/capabilities/radio_tx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_tx_gain_control.h"
#include "ocudu/radio/radio_factory.h"
#include "ocudu/support/executors/task_worker.h"
#include <SoapySDR/Device.hpp>
#include <SoapySDR/Errors.h>
#include <SoapySDR/Formats.h>
#include <SoapySDR/Registry.hpp>
#include <atomic>
#include <chrono>
#include <cstring>
#include <gtest/gtest.h>
#include <map>
#include <mutex>
#include <thread>

using namespace ocudu;

namespace {

/// Observations of the mock device shared with the tests.
struct mock_state {
  std::mutex                 mutex;
  std::map<uint64_t, ci16_t> air;
  double                     tx_gain          = -1;
  double                     rx_gain          = -1;
  double                     tx_freq          = -1;
  bool                       inject_underflow = false;
  std::atomic<bool>          has_time{true};
};

mock_state& state()
{
  static mock_state s;
  return s;
}

/// SoapySDR device that sends the transmitted samples back to the receiver, keyed by timestamp.
class mock_loopback_device : public SoapySDR::Device
{
public:
  using SoapySDR::Device::setFrequency;

  std::string getDriverKey() const override { return "ocudu_mock"; }
  std::string getHardwareKey() const override { return "loopback"; }
  size_t      getNumChannels(const int) const override { return 1; }

  void   setSampleRate(const int, const size_t, const double rate) override { srate = rate; }
  double getSampleRate(const int, const size_t) const override { return srate; }

  void setGain(const int direction, const size_t, const double value) override
  {
    (direction == SOAPY_SDR_TX ? state().tx_gain : state().rx_gain) = value;
  }
  void setFrequency(const int direction, const size_t, const double freq, const SoapySDR::Kwargs&) override
  {
    if (direction == SOAPY_SDR_TX) {
      state().tx_freq = freq;
    }
  }
  std::vector<std::string> listAntennas(const int, const size_t) const override { return {"A"}; }
  void                     setAntenna(const int, const size_t, const std::string&) override {}
  std::string              getAntenna(const int, const size_t) const override { return "A"; }

  bool      hasHardwareTime(const std::string&) const override { return state().has_time; }
  long long getHardwareTime(const std::string&) const override
  {
    return static_cast<long long>(static_cast<double>(rx_next) * 1e9 / srate);
  }
  void setHardwareTime(const long long, const std::string&) override {}

  SoapySDR::Stream* setupStream(const int          direction,
                                const std::string& format,
                                const std::vector<size_t>&,
                                const SoapySDR::Kwargs&) override
  {
    if (format != SOAPY_SDR_CS16) {
      throw std::runtime_error("unsupported format");
    }
    return reinterpret_cast<SoapySDR::Stream*>(direction == SOAPY_SDR_TX ? &tx_token : &rx_token);
  }
  void   closeStream(SoapySDR::Stream*) override {}
  size_t getStreamMTU(SoapySDR::Stream*) const override { return 100; }

  int activateStream(SoapySDR::Stream* s, const int flags, const long long time_ns, const size_t) override
  {
    if (s == reinterpret_cast<SoapySDR::Stream*>(&rx_token) && (flags & SOAPY_SDR_HAS_TIME)) {
      rx_next = static_cast<uint64_t>(std::llround(static_cast<double>(time_ns) * srate / 1e9));
    }
    return 0;
  }
  int deactivateStream(SoapySDR::Stream*, const int, const long long) override { return 0; }

  int writeStream(SoapySDR::Stream*,
                  const void* const* buffs,
                  const size_t       num_elems,
                  int&               flags,
                  const long long    time_ns,
                  const long         timeout_us) override
  {
    if (flags & SOAPY_SDR_HAS_TIME) {
      tx_next = static_cast<uint64_t>(std::llround(static_cast<double>(time_ns) * srate / 1e9));
    }
    const auto*                 in = static_cast<const int16_t*>(buffs[0]);
    std::lock_guard<std::mutex> lock(state().mutex);
    for (size_t i = 0; i != num_elems; ++i) {
      state().air[tx_next++] = ci16_t(in[2 * i], in[2 * i + 1]);
    }
    return static_cast<int>(num_elems);
  }

  int readStream(SoapySDR::Stream*,
                 void* const* buffs,
                 const size_t num_elems,
                 int&         flags,
                 long long&   time_ns,
                 const long) override
  {
    auto*  out = static_cast<int16_t*>(buffs[0]);
    size_t n   = std::min<size_t>(num_elems, 100);
    flags      = SOAPY_SDR_HAS_TIME;
    time_ns    = static_cast<long long>(std::llround(static_cast<double>(rx_next) * 1e9 / srate));
    std::lock_guard<std::mutex> lock(state().mutex);
    for (size_t i = 0; i != n; ++i) {
      auto it        = state().air.find(rx_next + i);
      out[2 * i]     = it == state().air.end() ? 0 : it->second.real();
      out[2 * i + 1] = it == state().air.end() ? 0 : it->second.imag();
    }
    rx_next += n;
    return static_cast<int>(n);
  }

  int readStreamStatus(SoapySDR::Stream*, size_t&, int&, long long&, const long timeout_us) override
  {
    {
      std::lock_guard<std::mutex> lock(state().mutex);
      if (state().inject_underflow) {
        state().inject_underflow = false;
        return SOAPY_SDR_UNDERFLOW;
      }
    }
    std::this_thread::sleep_for(std::chrono::microseconds(std::min<long>(timeout_us, 1000)));
    return SOAPY_SDR_TIMEOUT;
  }

private:
  double   srate    = 1.92e6;
  uint64_t rx_next  = 0;
  uint64_t tx_next  = 0;
  int      tx_token = 0;
  int      rx_token = 0;
};

SoapySDR::KwargsList find_mock(const SoapySDR::Kwargs&)
{
  SoapySDR::Kwargs k;
  k["driver"] = "ocudu_mock";
  return {k};
}

SoapySDR::Device* make_mock(const SoapySDR::Kwargs&)
{
  return new mock_loopback_device();
}

SoapySDR::Registry mock_registration("ocudu_mock", &find_mock, &make_mock, SOAPY_SDR_ABI_VERSION);

class event_spy : public radio_event_notifier
{
public:
  void on_radio_rt_event(const event_description& description) override
  {
    switch (description.type) {
      case radio_event_type::START_OF_BURST:
        ++start_of_burst;
        break;
      case radio_event_type::END_OF_BURST:
        ++end_of_burst;
        break;
      case radio_event_type::UNDERFLOW:
        ++underflow;
        break;
      default:
        break;
    }
  }
  std::atomic<unsigned> start_of_burst{0};
  std::atomic<unsigned> end_of_burst{0};
  std::atomic<unsigned> underflow{0};
};

radio_configuration::radio make_config()
{
  radio_configuration::radio   config;
  radio_configuration::stream  stream;
  radio_configuration::channel channel;
  channel.freq.center_frequency_Hz = 3.5e9;
  channel.freq.lo_frequency_Hz     = 0;
  channel.gain_dB                  = 20.0;
  stream.channels.push_back(channel);
  config.tx_streams.push_back(stream);
  config.rx_streams.push_back(stream);
  config.clock.sync       = radio_configuration::clock_sources::source::DEFAULT;
  config.clock.clock      = radio_configuration::clock_sources::source::DEFAULT;
  config.sampling_rate_Hz = 1.92e6;
  config.otw_format       = radio_configuration::over_the_wire_format::DEFAULT;
  config.tx_mode          = radio_configuration::transmission_mode::continuous;
  config.power_ramping_us = 0.0F;
  config.args             = "driver=ocudu_mock";
  config.log_level        = ocudulog::basic_levels::warning;
  return config;
}

} // namespace

TEST(RadioSoapyHelpersTest, ParsesArguments)
{
  auto ok = soapy_parse_args("a=1,bandwidth=10e6,,antenna=TX/RX");
  ASSERT_TRUE(ok.has_value());
  ASSERT_EQ(ok->size(), 3U);
  ASSERT_EQ(ok->at("antenna"), "TX/RX");
  ASSERT_TRUE(soapy_parse_args("").has_value());
  ASSERT_FALSE(soapy_parse_args("novalue").has_value());
  ASSERT_FALSE(soapy_parse_args("=1").has_value());
  ASSERT_FALSE(soapy_parse_args("key=").has_value());
  ASSERT_FALSE(soapy_parse_args("bad key=1").has_value());
}

TEST(RadioSoapyHelpersTest, ConvertsTimeBothWays)
{
  const double srate = 1.92e6;
  for (uint64_t ts : {0ULL, 1ULL, 1920ULL, 123456789ULL}) {
    ASSERT_EQ(soapy_ns_to_samples(soapy_samples_to_ns(ts, srate), srate), ts);
  }
  ASSERT_EQ(soapy_ns_to_samples(-5, srate), 0U);
}

TEST(RadioSoapyValidatorTest, RejectsInvalidConfigurations)
{
  radio_config_soapy_config_validator validator;
  ASSERT_TRUE(validator.is_configuration_valid(make_config()));

  auto cfg             = make_config();
  cfg.sampling_rate_Hz = 0;
  ASSERT_FALSE(validator.is_configuration_valid(cfg));

  cfg = make_config();
  cfg.tx_streams.clear();
  ASSERT_FALSE(validator.is_configuration_valid(cfg));

  cfg                                                          = make_config();
  cfg.tx_streams.front().channels.front().freq.lo_frequency_Hz = 1e6;
  ASSERT_FALSE(validator.is_configuration_valid(cfg));

  cfg                                                              = make_config();
  cfg.tx_streams.front().channels.front().freq.center_frequency_Hz = 0;
  ASSERT_FALSE(validator.is_configuration_valid(cfg));

  cfg                         = make_config();
  cfg.rx_streams.front().args = "garbage";
  ASSERT_FALSE(validator.is_configuration_valid(cfg));
}

class RadioSoapyLoopbackTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    {
      std::lock_guard<std::mutex> lock(state().mutex);
      state().air.clear();
      state().inject_underflow = false;
    }
    state().has_time = true;
    worker           = std::make_unique<task_worker>("soapy_async", 16);
    executor         = make_task_executor_ptr(*worker);
    factory          = create_radio_factory("soapy");
    ASSERT_NE(factory, nullptr);
  }
  void TearDown() override { worker->stop(); }

  /// Transmits a block of ramp samples at the given timestamp.
  void transmit_ramp(radio_session& session, uint64_t ts, unsigned n, int16_t first)
  {
    baseband_gateway_buffer_dynamic buffer(1, n);
    for (unsigned i = 0; i != n; ++i) {
      buffer[0][i] = ci16_t(static_cast<int16_t>(first + i), static_cast<int16_t>(-(first + static_cast<int>(i))));
    }
    baseband_gateway_transmitter_metadata md = {};
    md.ts                                    = ts;
    md.is_empty                              = false;
    session.get_baseband_gateway(0).get_transmitter().transmit(buffer.get_reader(), md);
  }

  std::unique_ptr<task_worker>   worker;
  std::unique_ptr<task_executor> executor;
  std::unique_ptr<radio_factory> factory;
  event_spy                      notifier;
};

TEST_F(RadioSoapyLoopbackTest, SamplesComeBackAtTheirTimestamps)
{
  auto session = factory->create(make_config(), *executor, notifier);
  ASSERT_NE(session, nullptr);

  const uint64_t init = 4900;
  session->start(init);

  transmit_ramp(*session, 5000, 100, 1);
  transmit_ramp(*session, 5100, 100, 101);

  baseband_gateway_buffer_dynamic rx(1, 300);
  auto                            md = session->get_baseband_gateway(0).get_receiver().receive(rx.get_writer());
  ASSERT_EQ(md.ts, init);

  for (unsigned i = 0; i != 300; ++i) {
    const uint64_t ts = md.ts + i;
    if (ts >= 5000 && ts < 5200) {
      const int v = static_cast<int>(ts - 5000) + 1;
      ASSERT_EQ(rx[0][i], ci16_t(static_cast<int16_t>(v), static_cast<int16_t>(-v))) << "ts=" << ts;
    } else {
      ASSERT_EQ(rx[0][i], ci16_t(0, 0)) << "ts=" << ts;
    }
  }

  // Contiguous blocks form a single burst.
  ASSERT_EQ(notifier.start_of_burst, 1U);
  session->stop();
}

TEST_F(RadioSoapyLoopbackTest, GapStartsNewBurstAndEmptyBlockEndsIt)
{
  auto session = factory->create(make_config(), *executor, notifier);
  ASSERT_NE(session, nullptr);
  session->start(0);

  transmit_ramp(*session, 1000, 50, 1);
  transmit_ramp(*session, 2000, 50, 1);
  ASSERT_EQ(notifier.start_of_burst, 2U);

  baseband_gateway_buffer_dynamic       empty(1, 10);
  baseband_gateway_transmitter_metadata md = {};
  md.ts                                    = 3000;
  md.is_empty                              = true;
  session->get_baseband_gateway(0).get_transmitter().transmit(empty.get_reader(), md);
  ASSERT_GE(notifier.end_of_burst, 1U);
  session->stop();
}

TEST_F(RadioSoapyLoopbackTest, ReportsUnderflowFromStreamStatus)
{
  auto session = factory->create(make_config(), *executor, notifier);
  ASSERT_NE(session, nullptr);
  session->start(0);
  {
    std::lock_guard<std::mutex> lock(state().mutex);
    state().inject_underflow = true;
  }
  for (unsigned i = 0; i != 500 && notifier.underflow == 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  ASSERT_EQ(notifier.underflow, 1U);
  session->stop();
}

TEST_F(RadioSoapyLoopbackTest, ControlsReachTheDevice)
{
  auto session = factory->create(make_config(), *executor, notifier);
  ASSERT_NE(session, nullptr);
  // The initial configuration is applied.
  ASSERT_EQ(state().tx_gain, 20.0);
  ASSERT_EQ(state().tx_freq, 3.5e9);

  auto& registry = session->get_capabilities_registry();
  auto* tx_gain  = registry.get<radio_tx_gain_control>();
  auto* tx_freq  = registry.get<radio_tx_frequency_control>();
  ASSERT_NE(tx_gain, nullptr);
  ASSERT_NE(tx_freq, nullptr);
  ASSERT_TRUE(tx_gain->set_tx_gain(0, 33.0));
  ASSERT_EQ(state().tx_gain, 33.0);
  ASSERT_FALSE(tx_gain->set_tx_gain(5, 33.0));
  ASSERT_TRUE(tx_freq->set_tx_freq(0, 3.6e9));
  ASSERT_EQ(state().tx_freq, 3.6e9);
  ASSERT_FALSE(tx_freq->set_tx_freq(3, 3.6e9));
}

TEST_F(RadioSoapyLoopbackTest, FailsWhenTheDeviceIsMissing)
{
  auto cfg = make_config();
  cfg.args = "driver=does_not_exist";
  ASSERT_EQ(factory->create(cfg, *executor, notifier), nullptr);
}

TEST_F(RadioSoapyLoopbackTest, ReadsTimeFromTheDevice)
{
  auto session = factory->create(make_config(), *executor, notifier);
  ASSERT_NE(session, nullptr);
  session->start(1000);
  baseband_gateway_buffer_dynamic rx(1, 200);
  session->get_baseband_gateway(0).get_receiver().receive(rx.get_writer());
  ASSERT_EQ(session->read_current_time(), 1200U);
  session->stop();
}
