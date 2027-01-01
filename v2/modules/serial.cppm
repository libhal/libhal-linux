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

export module hal.gnu_linux:serial;

import std;

import hal;

import :file;

namespace hal::gnu_linux::inline v2 {
/// Copies what an open file receives into a circular buffer, on a thread of
/// its own
class receiver
{
public:
  /**
   * @brief Get ready to receive. Call `start()` to begin.
   *
   * @param p_descriptor - the file to read from
   * @param p_buffer - where the data goes. It must hold at least one byte.
   * @throws hal::io_error - if Linux can't make the event that stops the thread
   */
  receiver(int p_descriptor,
           std::span<hal::byte> p_buffer [[clang::lifetimebound]]);
  receiver(receiver const&) = delete;
  receiver& operator=(receiver const&) = delete;
  receiver(receiver&&) = delete;
  receiver& operator=(receiver&&) = delete;
  /// Stops the thread
  ~receiver();

  /// Start the thread. It runs until this object is destroyed, or until the
  /// file has no more data to give, such as when an adapter is unplugged.
  void start();
  /// Where the received data is
  [[nodiscard]] hal::circular_span<hal::byte const> buffer() const;
  /// How many bytes have been received
  [[nodiscard]] hal::usize count() const;

private:
  void run();

  int m_descriptor;
  /// An eventfd: a file that holds a counter, and has data to read while the
  /// counter isn't 0. The thread sleeps until a file it watches has data, so
  /// only a file can wake it. The destructor adds to this one to stop it.
  open_file m_stop;
  std::span<hal::byte> m_buffer;
  std::atomic<hal::usize> m_count = 0;
  std::thread m_thread;
};

// TODO(#14): Remove the warning below once this is tested on hardware.
/**
 * @brief A serial port on Linux, such as a USB-to-serial adapter
 *
 * @warning Not tested on hardware yet. It was only tested with
 * pseudo-terminals, which have no baud rate, parity or signals.
 *
 * Usage:
 *
 * ```cpp
 * using namespace mp_units::si::unit_symbols;
 * using namespace std::string_view_literals;
 *
 * std::array<hal::byte, 4096> receive_buffer{};
 * hal::gnu_linux::serial port(
 *   "/dev/ttyUSB0", receive_buffer, { .baud_rate = 2 * MHz });
 *
 * hal::write(port, "Hello\n"sv);
 * ```
 *
 * USB-to-serial adapters are `/dev/ttyUSB*` or `/dev/ttyACM*`, and
 * `/dev/serial0` is the port on a Raspberry Pi's header. Most distributions
 * only let members of the `dialout` group open them:
 *
 * ```sh
 * sudo usermod -aG dialout $USER  # Takes effect at the next login
 * ```
 *
 * A background thread copies received data into the receive buffer, so nothing
 * is lost while the application does something else, until the buffer wraps
 * and overwrites data that wasn't read.
 *
 * Any baud rate works, not only the standard ones, as long as the port's
 * hardware supports it.
 *
 * A write throws `hal::timed_out` if the port stops taking data. How long it
 * waits first depends on the baud rate, because the port can need to send
 * almost everything it holds before it has space again. The limit is twice the
 * time that 16 KiB takes, plus 100 ms: 0.3 seconds at 2,000,000 baud, 3 seconds
 * at 115,200 and 34 seconds at 9,600.
 *
 * Linux turns on a port's DTR and RTS signals when it opens the port, and this
 * driver can't prevent that. Many boards wire them to their chip's reset and
 * boot mode pins, so opening the port can leave the chip in its bootloader.
 * For a board with DTR on reset and RTS on boot mode, start its application
 * like this:
 *
 * ```cpp
 * port.rts(false);
 * port.dtr(true);
 * hal::sleep_for(100ms);
 * port.dtr(false);
 * ```
 *
 * A driver that takes a pin can use these signals too: `serial::output_pin` is
 * a `hal::output_pin` for DTR or RTS, and `serial::input_pin` is a
 * `hal::input_pin` for DSR or CTS:
 *
 * ```cpp
 * using hal::gnu_linux::serial;
 * serial::output_pin reset(port, serial::output_signal::dtr);
 * reset.level(false);
 * ```
 */
export class serial final : public hal::serial
{
public:
  /// The signals that this computer drives
  enum class output_signal : hal::u8
  {
    /// Data terminal ready
    dtr,
    /// Request to send
    rts
  };

  /// The signals that the device drives
  enum class input_signal : hal::u8
  {
    /// Data set ready
    dsr,
    /// Clear to send
    cts
  };

  class output_pin;
  class input_pin;

  /**
   * @brief Open a serial port
   *
   * No other program can open the port until this object is destroyed, except
   * one that runs as root.
   *
   * @param p_path - the port's device file, such as "/dev/ttyUSB0"
   * @param p_receive_buffer - where received data goes, the oldest overwritten
   * first. It must outlive the driver and hold at least one byte.
   * @param p_settings - the baud rate, stop bits and parity to start with
   * @throws hal::argument_out_of_domain - if `p_receive_buffer` is empty
   * @throws hal::no_such_device - if there's no such file, or it isn't a
   * serial port
   * @throws hal::device_or_resource_busy - if another program has the port
   * open
   * @throws hal::operation_not_permitted - if this program isn't allowed to
   * open the port
   * @throws hal::operation_not_supported - if the port refuses the settings
   * @throws hal::io_error - if the port can't be opened for another reason
   */
  explicit serial(std::string_view p_path,
                  std::span<hal::byte> p_receive_buffer
                  [[clang::lifetimebound]],
                  settings const& p_settings = {});

  serial(serial const&) = delete;
  serial& operator=(serial const&) = delete;
  serial(serial&&) = delete;
  serial& operator=(serial&&) = delete;

  /**
   * @brief Turn the DTR (data terminal ready) signal on or off
   *
   * On a USB-to-serial adapter with 3.3 V or 5 V pins, the DTR pin is low
   * while the signal is on.
   *
   * @param p_on - true turns the signal on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  void dtr(bool p_on);

  /**
   * @brief Whether the DTR (data terminal ready) signal is on
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool dtr();

  /**
   * @brief Turn the RTS (request to send) signal on or off
   *
   * On a USB-to-serial adapter with 3.3 V or 5 V pins, the RTS pin is low
   * while the signal is on.
   *
   * @param p_on - true turns the signal on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  void rts(bool p_on);

  /**
   * @brief Whether the RTS (request to send) signal is on
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool rts();

  /**
   * @brief Whether the device is turning on DSR (data set ready)
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool dsr();

  /**
   * @brief Whether the device is turning on CTS (clear to send)
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool cts();

private:
  /**
   * Waits for data that's already written to go out at the old settings. A
   * pseudo-terminal has no baud rate, so it accepts them all.
   *
   * @throws hal::operation_not_supported - if the port's hardware can't do the
   * baud rate, stop bits or parity. The settings stay as they were. Many ports
   * don't have `parity::forced1` and `parity::forced0`.
   * @throws hal::not_connected - if the port was unplugged
   */
  void driver_configure(settings const& p_settings) override;
  /**
   * Returns once Linux has taken all of the data, which can be before it's
   * sent.
   *
   * @throws hal::timed_out - if the port takes no data for `m_write_limit`
   * @throws hal::not_connected - if the port was unplugged
   * @throws hal::io_error - if the write fails for another reason
   */
  void driver_write(mem::scatter_span<hal::byte const> p_data) override;
  hal::circular_span<hal::byte const> driver_receive_buffer() override;
  hal::usize driver_receive_count() override;

  void signal(int p_signal, bool p_on);
  bool signal(int p_signal);
  /// Throw the exception that matches errno
  [[noreturn]] void throw_errno();

  open_file m_port;
  receiver m_receiver;
  /// How long a write waits for the port to take more data. driver_configure()
  /// sets it.
  std::chrono::microseconds m_write_limit{};
};

/**
 * @brief A serial port's DTR or RTS signal, as a `hal::output_pin`
 *
 * `level(true)` drives the pin high, which turns the signal off: on adapters
 * with 3.3 V or 5 V pins, a signal's pin is low while the signal is on. An
 * adapter with RS-232 voltages, such as one with a 9-pin connector, does the
 * opposite, so its pin goes low for `level(true)`.
 *
 * Making a pin doesn't change its level. Linux turns DTR and RTS on when it
 * opens the port, so both pins start low.
 */
class serial::output_pin final : public hal::output_pin
{
public:
  /**
   * @brief Make a pin from one of a port's signals
   *
   * @param p_port - the port. It must outlive the pin.
   * @param p_signal - the signal to drive
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  output_pin(hal::ref<serial> p_port [[clang::lifetimebound]],
             output_signal p_signal);

private:
  /**
   * The pin has nothing to configure.
   *
   * @throws hal::operation_not_supported - if the settings ask for a pull
   * resistor or open drain
   */
  void driver_configure(hal::pin_settings const& p_settings) override;
  /// @throws hal::not_connected - if the port was unplugged
  bool driver_level() override;
  /// @throws hal::not_connected - if the port was unplugged
  void driver_level(bool p_high) override;

  hal::ref<serial> m_port;
  /// The signal's bit in Linux's set of signals
  int m_signal;
};

/**
 * @brief A serial port's DSR or CTS signal, as a `hal::input_pin`
 *
 * `level()` is true while the pin is high, which means that the signal is off:
 * on adapters with 3.3 V or 5 V pins, a signal's pin is low while the signal is
 * on. An adapter with RS-232 voltages, such as one with a 9-pin connector, does
 * the opposite.
 */
class serial::input_pin final : public hal::input_pin
{
public:
  /**
   * @brief Make a pin from one of a port's signals
   *
   * @param p_port - the port. It must outlive the pin.
   * @param p_signal - the signal to read
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  input_pin(hal::ref<serial> p_port [[clang::lifetimebound]],
            input_signal p_signal);

private:
  /**
   * The pin has nothing to configure.
   *
   * @throws hal::operation_not_supported - if the settings ask for a pull
   * resistor
   */
  void driver_configure(hal::pin_settings const& p_settings) override;
  /// @throws hal::not_connected - if the port was unplugged
  bool driver_level() override;

  hal::ref<serial> m_port;
  /// The signal's bit in Linux's set of signals
  int m_signal;
};
}  // namespace hal::gnu_linux::inline v2
