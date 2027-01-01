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

// <asm/termbits.h> has Linux's own request for setting a serial port's format,
// which takes any baud rate. The standard one, in <termios.h>, only takes a
// fixed list of rates, and the two headers can't be used together.
#include <asm/termbits.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <unistd.h>

module hal.gnu_linux;

import std;

import hal;

import :file;
import :serial;

namespace hal::gnu_linux::inline v2 {
namespace {
/// Make the event that stops a receiver's thread
int make_event(void const* p_instance)
{
  auto const descriptor = ::eventfd(0, EFD_CLOEXEC);
  if (descriptor < 0) {
    throw hal::io_error(p_instance);
  }
  return descriptor;
}
}  // namespace

receiver::receiver(int p_descriptor, std::span<hal::byte> p_buffer)
  : m_descriptor(p_descriptor)
  , m_stop(make_event(this))
  , m_buffer(p_buffer)
{
}

receiver::~receiver()
{
  if (m_thread.joinable()) {
    eventfd_t const anything = 1;
    // This can't fail: the counter is 0, so it has room
    std::ignore = ::eventfd_write(m_stop.descriptor(), anything);
    m_thread.join();
  }
}

void receiver::start()
{
  m_thread = std::thread(&receiver::run, this);
}

hal::circular_span<hal::byte const> receiver::buffer() const
{
  return m_buffer;
}

hal::usize receiver::count() const
{
  // Acquire pairs with the release in run(), so that the bytes this count
  // covers are visible to the caller
  return m_count.load(std::memory_order_acquire);
}

void receiver::run()
{
  while (true) {
    // poll() sleeps until one of the files has data to read, and sets its
    // `revents`. The -1 means that it has no time limit.
    std::array<pollfd, 2> files{ {
      { .fd = m_descriptor, .events = POLLIN, .revents = 0 },
      { .fd = m_stop.descriptor(), .events = POLLIN, .revents = 0 },
    } };
    if (::poll(files.data(), files.size(), -1) < 0) {
      // EINTR: a signal for this program ended the wait early
      if (errno == EINTR) {
        continue;
      }
      return;
    }
    if (files[1].revents != 0) {
      return;
    }

    // Read straight into the buffer, up to its end
    auto const count = m_count.load(std::memory_order_relaxed);
    auto const space = m_buffer.subspan(count % m_buffer.size());
    auto const received = ::read(m_descriptor, space.data(), space.size());
    if (received > 0) {
      m_count.store(count + static_cast<hal::usize>(received),
                    std::memory_order_release);
    } else if ((received == 0) or ((errno != EAGAIN) and (errno != EINTR))) {
      // No more data will come
      return;
    }
  }
}

serial::serial(std::string_view p_path,
               std::span<hal::byte> p_receive_buffer,
               settings const& p_settings)
  // - O_NOCTTY: don't let the port become this program's terminal, whose
  //   control characters could stop the program.
  // - O_NONBLOCK: don't wait for the device to turn on its carrier detect
  //   signal. It also keeps read() and write() from waiting, which poll() does
  //   instead, with a time limit.
  // - O_CLOEXEC: don't share the port with programs that this one starts.
  : m_port(
      open_device(p_path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC, this))
  , m_receiver(m_port.descriptor(), p_receive_buffer)
{
  if (p_receive_buffer.empty()) {
    throw hal::argument_out_of_domain(this);
  }
  // Only a serial port has a format to get
  termios2 format{};
  if (::ioctl(m_port.descriptor(), TCGETS2, &format) != 0) {
    throw hal::no_such_device(0, this);
  }
  // Refuse to share the port. Two programs that read from one port each get
  // part of the data.
  if (::ioctl(m_port.descriptor(), TIOCEXCL) != 0) {
    throw_errno();
  }

  driver_configure(p_settings);

  // Last, so that nothing is received at the wrong settings
  m_receiver.start();
}

void serial::throw_errno()
{
  switch (errno) {
    // What Linux reports for an unplugged adapter
    case ENODEV:
    case ENXIO:
    case EIO:
      throw hal::not_connected(this);
    case ENOTTY:
    case EINVAL:
      throw hal::operation_not_supported(this);
    default:
      throw hal::io_error(this);
  }
}

void serial::driver_configure(settings const& p_settings)
{
  auto const port = m_port.descriptor();
  termios2 previous{};
  if (::ioctl(port, TCGETS2, &previous) != 0) {
    throw_errno();
  }

  // Pass every byte through unchanged: no line editing, echo or flow control
  termios2 format = previous;
  format.c_iflag = 0;
  format.c_oflag = 0;
  format.c_lflag = 0;
  // A read has data as soon as one byte arrives
  format.c_cc[VMIN] = 1;
  format.c_cc[VTIME] = 0;
  // 8 data bits, receive data, and ignore the carrier detect signal. BOTHER
  // means that the baud rate is the number in c_ospeed, for both directions.
  format.c_cflag = CS8 | CREAD | CLOCAL | BOTHER;

  if (p_settings.stop == settings::stop_bits::two) {
    format.c_cflag |= CSTOPB;
  }

  // CMSPAR makes the parity bit the same for every byte: 1 with PARODD, and 0
  // without
  switch (p_settings.parity) {
    case settings::parity::none:
      break;
    case settings::parity::even:
      format.c_cflag |= PARENB;
      break;
    case settings::parity::odd:
      format.c_cflag |= PARENB | PARODD;
      break;
    case settings::parity::forced1:
      format.c_cflag |= PARENB | CMSPAR | PARODD;
      break;
    case settings::parity::forced0:
      format.c_cflag |= PARENB | CMSPAR;
      break;
  }

  hal::i64 const baud_rate =
    p_settings.baud_rate.numerical_value_in(mp_units::si::hertz);
  // A rate of 0 tells Linux to hang up
  if (baud_rate <= 0) {
    throw hal::operation_not_supported(this);
  }
  format.c_ospeed = static_cast<speed_t>(baud_rate);
  format.c_ispeed = format.c_ospeed;

  // The W is for wait: data that's already written goes out at the old settings
  if (::ioctl(port, TCSETSW2, &format) != 0) {
    throw_errno();
  }

  // Linux doesn't report an error for what the hardware can't do. It changes
  // the format to what the port does instead, so read it back.
  termios2 actual{};
  if (::ioctl(port, TCGETS2, &actual) != 0) {
    throw_errno();
  }
  constexpr tcflag_t checked = CSIZE | CSTOPB | PARENB | PARODD | CMSPAR;
  // A port divides its clock to make the baud rate, so it's rarely exact
  constexpr hal::i64 allowed_percent = 3;
  auto const difference = std::abs(hal::i64{ actual.c_ospeed } - baud_rate);
  if (((actual.c_cflag & checked) != (format.c_cflag & checked)) or
      ((difference * 100) > (baud_rate * allowed_percent))) {
    std::ignore = ::ioctl(port, TCSETS2, &previous);
    throw hal::operation_not_supported(this);
  }

  // Linux says that a port can take more data once it has fewer than 256 bytes
  // left to send. A UART's driver holds 4 KiB, and this leaves room for drivers
  // that hold more. Doubling the time covers the extra bits per byte with
  // parity or two stop bits.
  constexpr hal::i64 buffer_bytes = 16'384;
  constexpr hal::i64 bits_per_byte = 10;
  constexpr hal::i64 buffer_bits = buffer_bytes * bits_per_byte;
  constexpr hal::i64 microseconds_per_second = 1'000'000;

  using namespace std::chrono_literals;
  auto const buffer_time = std::chrono::microseconds(
    (buffer_bits * microseconds_per_second) / baud_rate);
  m_write_limit = (2 * buffer_time) + 100ms;
}

void serial::driver_write(mem::scatter_span<hal::byte const> p_data)
{
  auto const port = m_port.descriptor();
  for (auto remaining : p_data.spans()) {
    while (not remaining.empty()) {
      auto const written = ::write(port, remaining.data(), remaining.size());
      if (written > 0) {
        remaining = remaining.subspan(static_cast<hal::usize>(written));
        continue;
      }
      if ((written < 0) and (errno != EAGAIN) and (errno != EINTR)) {
        throw_errno();
      }

      // Linux's own buffer is full, so wait for space in it. poll() returns 0
      // when the time is up.
      pollfd file{ .fd = port, .events = POLLOUT, .revents = 0 };
      auto const limit =
        std::chrono::ceil<std::chrono::milliseconds>(m_write_limit);
      if (::poll(&file, 1, static_cast<int>(limit.count())) == 0) {
        throw hal::timed_out(this);
      }
    }
  }
}

hal::circular_span<hal::byte const> serial::driver_receive_buffer()
{
  return m_receiver.buffer();
}

hal::usize serial::driver_receive_count()
{
  return m_receiver.count();
}

void serial::signal(int p_signal, bool p_on)
{
  // TIOCMBIS turns signals on, and TIOCMBIC turns them off
  if (::ioctl(m_port.descriptor(), p_on ? TIOCMBIS : TIOCMBIC, &p_signal) !=
      0) {
    throw_errno();
  }
}

bool serial::signal(int p_signal)
{
  // TIOCMGET gets the state of every signal, one bit each
  int signals = 0;
  if (::ioctl(m_port.descriptor(), TIOCMGET, &signals) != 0) {
    throw_errno();
  }
  return (static_cast<unsigned>(signals) & static_cast<unsigned>(p_signal)) !=
         0U;
}

void serial::dtr(bool p_on)
{
  signal(TIOCM_DTR, p_on);
}

bool serial::dtr()
{
  return signal(TIOCM_DTR);
}

void serial::rts(bool p_on)
{
  signal(TIOCM_RTS, p_on);
}

bool serial::rts()
{
  return signal(TIOCM_RTS);
}

bool serial::dsr()
{
  return signal(TIOCM_DSR);
}

bool serial::cts()
{
  return signal(TIOCM_CTS);
}

serial::output_pin::output_pin(hal::ref<serial> p_port, output_signal p_signal)
  : m_port(p_port)
  , m_signal(p_signal == output_signal::dtr ? TIOCM_DTR : TIOCM_RTS)
{
  // Throws if the port doesn't have the signal
  std::ignore = m_port->signal(m_signal);
}

void serial::output_pin::driver_configure(hal::pin_settings const& p_settings)
{
  if ((p_settings.resistor != hal::pin_resistor::none) or
      p_settings.open_drain) {
    throw hal::operation_not_supported(this);
  }
}

bool serial::output_pin::driver_level()
{
  return not m_port->signal(m_signal);
}

void serial::output_pin::driver_level(bool p_high)
{
  m_port->signal(m_signal, not p_high);
}

serial::input_pin::input_pin(hal::ref<serial> p_port, input_signal p_signal)
  : m_port(p_port)
  , m_signal(p_signal == input_signal::dsr ? TIOCM_DSR : TIOCM_CTS)
{
  // Throws if the port doesn't have the signal
  std::ignore = m_port->signal(m_signal);
}

void serial::input_pin::driver_configure(hal::pin_settings const& p_settings)
{
  if (p_settings.resistor != hal::pin_resistor::none) {
    throw hal::operation_not_supported(this);
  }
}

bool serial::input_pin::driver_level()
{
  return not m_port->signal(m_signal);
}
}  // namespace hal::gnu_linux::inline v2
