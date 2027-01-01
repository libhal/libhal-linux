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

export module hal.gnu_linux:i2c;

import std;

import hal;

import :file;

namespace hal::gnu_linux::inline v2 {
// TODO(#16): Remove the warning below once this is tested on hardware.
/**
 * @brief An I2C bus on Linux, such as the one on a Raspberry Pi's header
 *
 * @warning Not tested on hardware yet. It was only tested with an emulated
 * Raspberry Pi 3.
 *
 * Usage:
 *
 * ```cpp
 * hal::gnu_linux::i2c bus("/dev/i2c-1");
 *
 * // Read register 0x75 of the device at address 0x68
 * std::array<hal::byte, 1> const register_address{ 0x75 };
 * auto const identity =
 *   hal::write_then_read<1>(bus, 0x68, { register_address });
 * ```
 *
 * `i2cdetect -l`, from the `i2c-tools` package, lists the buses. Most
 * distributions only let members of the `i2c` group open them.
 *
 * # Clock rate
 *
 * A program can't change the bus's clock rate on Linux. It's part of the
 * system's configuration. On a Raspberry Pi, this line in
 * `/boot/firmware/config.txt` turns the bus on at 400 kHz:
 *
 * ```
 * dtparam=i2c_arm=on,i2c_arm_baudrate=400000
 * ```
 *
 * Give this driver the same rate. It only uses the rate to work out how long a
 * transaction may take.
 *
 * # Time limit
 *
 * Linux has one time limit for everything that uses a bus, including its own
 * drivers, and it's usually 1 second. So a transaction on a stuck bus takes
 * that long to throw `hal::timed_out`. This driver raises Linux's limit for a
 * transaction that may take longer, and never lowers it.
 *
 * # Stack use
 *
 * Each transaction uses a little over 8 KB of its thread's stack. That only
 * matters for threads with a small one. For example, a new thread on Alpine
 * Linux gets 128 KB.
 *
 * # Errors
 *
 * Many of Linux's I2C drivers, such as the Raspberry Pi's, don't say which byte
 * a device didn't acknowledge. So this driver never throws `hal::broken_pipe`,
 * and `hal::no_such_device` can also mean that a device refused data.
 */
export class i2c final : public hal::i2c
{
public:
  /**
   * @brief Open an I2C bus
   *
   * @param p_path - the bus's file, such as "/dev/i2c-1"
   * @param p_settings - the clock rate that the system is configured for, and
   * how much longer transactions may take
   * @throws hal::argument_out_of_domain - if the clock rate is 0
   * @throws hal::no_such_device - if there's no such file, or it isn't an I2C
   * bus
   * @throws hal::operation_not_permitted - if this program isn't allowed to
   * open the bus
   * @throws hal::operation_not_supported - if the bus can only do SMBus
   * commands, such as the one on most PC motherboards
   * @throws hal::io_error - if the bus can't be opened for another reason
   */
  explicit i2c(std::string_view p_path,
               hal::i2c_settings const& p_settings = {});

private:
  /**
   * Linux can do at most 8,192 bytes each way in a transaction.
   *
   * @throws hal::message_size - if there's more data than that
   */
  void driver_transaction(hal::byte p_address,
                          mem::scatter_span<hal::byte const> p_data_out,
                          mem::scatter_span<hal::byte> p_data_in) override;
  /// Make sure Linux allows a transaction this much time
  void allow_time(hal::time_duration p_duration);

  open_file m_bus;
  hal::i2c_settings m_settings;
  /// Linux's own limit, which a program can set but not read. This is what
  /// Linux uses for most buses.
  hal::time_duration m_time_limit = std::chrono::seconds(1);
};
}  // namespace hal::gnu_linux::inline v2
