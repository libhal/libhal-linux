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
#include <linux/gpio.h>
#include <sys/ioctl.h>

module hal.gnu_linux;

import std;

import hal;

import :file;
import :pin;

namespace hal::gnu_linux::inline v2 {
namespace {
/// The flag for a pull resistor
hal::u64 resistor_flag(hal::pin_resistor p_resistor)
{
  switch (p_resistor) {
    case hal::pin_resistor::pull_up:
      return GPIO_V2_LINE_FLAG_BIAS_PULL_UP;
    case hal::pin_resistor::pull_down:
      return GPIO_V2_LINE_FLAG_BIAS_PULL_DOWN;
    case hal::pin_resistor::none:
      break;
  }
  return GPIO_V2_LINE_FLAG_BIAS_DISABLED;
}

/// Ask a GPIO chip for a pin. Linux gives a file for the pin, which works after
/// the chip's own file is closed.
int request_line(std::string_view p_chip,
                 hal::u32 p_pin,
                 void const* p_instance)
{
  open_file const chip(open_device(p_chip, O_RDWR | O_CLOEXEC, p_instance));

  // Without flags for a direction, Linux leaves the pin as it is
  gpio_v2_line_request request{};
  request.num_lines = 1;
  request.offsets[0] = p_pin;
  // The name that gpioinfo shows for what uses the pin
  std::ranges::copy(std::string_view("libhal"), std::begin(request.consumer));

  if (::ioctl(chip.descriptor(), GPIO_V2_GET_LINE_IOCTL, &request) != 0) {
    switch (errno) {
      case EBUSY:
        throw hal::device_or_resource_busy(p_instance);
      case EINVAL:
        throw hal::argument_out_of_domain(p_instance);
      case ENOTTY:
      case ENODEV:
        throw hal::no_such_device(0, p_instance);
      case EACCES:
      case EPERM:
        throw hal::operation_not_permitted(p_instance);
      default:
        throw hal::io_error(p_instance);
    }
  }
  return request.fd;
}
}  // namespace

gpio_line::gpio_line(std::string_view p_chip,
                     hal::u32 p_pin,
                     void const* p_instance)
  : m_line(request_line(p_chip, p_pin, p_instance))
  , m_instance(p_instance)
{
}

void gpio_line::throw_errno() const
{
  switch (errno) {
    case ENODEV:
      throw hal::not_connected(m_instance);
    case EINVAL:
    case EIO:
    case EPERM:
    case EOPNOTSUPP:
      throw hal::operation_not_supported(m_instance);
    default:
      throw hal::io_error(m_instance);
  }
}

void gpio_line::make_input(hal::pin_resistor p_resistor)
{
  gpio_v2_line_config config{};
  config.flags = GPIO_V2_LINE_FLAG_INPUT | resistor_flag(p_resistor);
  if (::ioctl(m_line.descriptor(), GPIO_V2_LINE_SET_CONFIG_IOCTL, &config) !=
      0) {
    throw_errno();
  }
}

void gpio_line::make_output(hal::pin_settings const& p_settings, bool p_high)
{
  gpio_v2_line_config config{};
  config.flags = GPIO_V2_LINE_FLAG_OUTPUT | resistor_flag(p_settings.resistor);
  if (p_settings.open_drain) {
    config.flags |= GPIO_V2_LINE_FLAG_OPEN_DRAIN;
  }
  // Linux drives the pin low unless the configuration has a level. Each bit of
  // the mask, and of the levels, is one of the pins in the request.
  config.num_attrs = 1;
  config.attrs[0].mask = 1;
  config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
  config.attrs[0].attr.values = p_high ? 1 : 0;
  if (::ioctl(m_line.descriptor(), GPIO_V2_LINE_SET_CONFIG_IOCTL, &config) !=
      0) {
    throw_errno();
  }
}

bool gpio_line::level() const
{
  gpio_v2_line_values values{ .bits = 0, .mask = 1 };
  if (::ioctl(m_line.descriptor(), GPIO_V2_LINE_GET_VALUES_IOCTL, &values) !=
      0) {
    throw_errno();
  }
  return values.bits != 0;
}

void gpio_line::level(bool p_high)
{
  gpio_v2_line_values values{ .bits = p_high ? 1U : 0U, .mask = 1 };
  if (::ioctl(m_line.descriptor(), GPIO_V2_LINE_SET_VALUES_IOCTL, &values) !=
      0) {
    throw_errno();
  }
}

input_pin::input_pin(std::string_view p_chip,
                     hal::u32 p_pin,
                     hal::pin_settings const& p_settings)
  : m_line(p_chip, p_pin, this)
{
  driver_configure(p_settings);
}

void input_pin::driver_configure(hal::pin_settings const& p_settings)
{
  m_line.make_input(p_settings.resistor);
}

bool input_pin::driver_level()
{
  return m_line.level();
}

output_pin::output_pin(std::string_view p_chip,
                       hal::u32 p_pin,
                       hal::pin_settings const& p_settings)
  : m_line(p_chip, p_pin, this)
  , m_high(m_line.level())
{
  driver_configure(p_settings);
}

void output_pin::driver_configure(hal::pin_settings const& p_settings)
{
  m_line.make_output(p_settings, m_high);
}

bool output_pin::driver_level()
{
  return m_line.level();
}

void output_pin::driver_level(bool p_high)
{
  m_line.level(p_high);
  m_high = p_high;
}
}  // namespace hal::gnu_linux::inline v2
