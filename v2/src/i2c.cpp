// Copyright 2026 Khalil Estell and the libhal contributors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

module;

#include <cerrno>

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>

module hal.gnu_linux;

import std;

import hal;
import scatter_span;

import :file;
import :i2c;

namespace hal::gnu_linux::inline v2 {
namespace {
template<typename T>
hal::usize total_size(mem::scatter_span<T> p_data)
{
  hal::usize size = 0;
  for (auto const part : p_data.spans()) {
    size += part.size();
  }
  return size;
}
}  // namespace

i2c::i2c(std::string_view p_path, hal::i2c_settings const& p_settings)
  : m_bus(open_device(p_path, O_RDWR | O_CLOEXEC, this))
  , m_settings(p_settings)
{
  if (m_settings.clock_rate <= 0 * mp_units::si::hertz) {
    throw hal::argument_out_of_domain(this);
  }
  // What the bus can do, one bit for each feature
  unsigned long features = 0;
  if (::ioctl(m_bus.descriptor(), I2C_FUNCS, &features) != 0) {
    throw hal::no_such_device(0, this);
  }
  if ((features & I2C_FUNC_I2C) == 0) {
    throw hal::operation_not_supported(this);
  }
}

void i2c::driver_transaction(hal::byte p_address,
                             mem::scatter_span<hal::byte const> p_data_out,
                             mem::scatter_span<hal::byte> p_data_in)
{
  auto const out_size = total_size(p_data_out);
  auto const in_size = total_size(p_data_in);
  constexpr hal::usize longest_message = 8'192;
  if ((out_size > longest_message) or (in_size > longest_message)) {
    throw hal::message_size(longest_message, this);
  }

  m_buffer.resize(out_size + in_size);
  std::span const buffer(m_buffer);
  auto const out = buffer.first(out_size);
  auto const in = buffer.subspan(out_size);
  auto copied = out.begin();
  for (auto const part : p_data_out.spans()) {
    copied = std::ranges::copy(part, copied).out;
  }

  // One message for each direction. Linux sends a start condition and the
  // address before each, and a stop condition after the last.
  std::array<i2c_msg, 2> messages{};
  hal::u32 count = 0;
  if (not out.empty()) {
    messages[count] = { .addr = p_address,
                        .flags = 0,
                        .len = static_cast<hal::u16>(out.size()),
                        .buf = out.data() };
    count++;
  }
  if (not in.empty()) {
    messages[count] = { .addr = p_address,
                        .flags = I2C_M_RD,
                        .len = static_cast<hal::u16>(in.size()),
                        .buf = in.data() };
    count++;
  }
  if (count == 0) {
    return;
  }

  // See "Timeout" in hal::i2c: 9 cycles for each byte, addresses included, one
  // for each start and one for the stop
  hal::i64 const bytes = static_cast<hal::i64>(out_size + in_size) + count;
  hal::i64 const cycles = (9 * bytes) + count + 1;
  hal::i64 const clock_rate =
    m_settings.clock_rate.numerical_value_in(mp_units::si::hertz);
  constexpr hal::i64 nanoseconds_per_second = 1'000'000'000;
  std::chrono::nanoseconds const length((cycles * nanoseconds_per_second) /
                                        clock_rate);
  // The limit on the slack only keeps the sum from overflowing
  hal::time_duration const longest_slack = std::chrono::hours(1);
  allow_time((2 * length) + std::min(m_settings.slack, longest_slack));

  i2c_rdwr_ioctl_data transaction{ .msgs = messages.data(), .nmsgs = count };
  if (::ioctl(m_bus.descriptor(), I2C_RDWR, &transaction) < 0) {
    switch (errno) {
      // Drivers use different codes for a device that doesn't acknowledge.
      // EREMOTEIO is the Raspberry Pi's.
      case ENXIO:
      case ENODEV:
      case EREMOTEIO:
        throw hal::no_such_device(p_address, this);
      case ETIMEDOUT:
        throw hal::timed_out(this);
      // Another controller won arbitration, or has the bus
      case EAGAIN:
      case EBUSY:
        throw hal::resource_unavailable_try_again(this);
      default:
        throw hal::io_error(this);
    }
  }

  auto remaining = in;
  for (auto const part : p_data_in.spans()) {
    std::ranges::copy(remaining.first(part.size()), part.begin());
    remaining = remaining.subspan(part.size());
  }
}

void i2c::allow_time(hal::time_duration p_duration)
{
  if (p_duration <= m_time_limit) {
    return;
  }
  // I2C_TIMEOUT counts in units of 10 ms
  using centiseconds = std::chrono::duration<unsigned long, std::centi>;
  auto const limit = std::chrono::ceil<centiseconds>(p_duration);
  if (::ioctl(m_bus.descriptor(), I2C_TIMEOUT, limit.count()) != 0) {
    throw hal::io_error(this);
  }
  m_time_limit = limit;
}
}  // namespace hal::gnu_linux::inline v2
