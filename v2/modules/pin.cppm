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

export module hal.gnu_linux:pin;

import std;

import hal;

import :file;

namespace hal::gnu_linux::inline v2 {
/// One pin of a GPIO chip, which no other program can use in the meantime
class gpio_line
{
public:
  /**
   * @brief Take a pin, without changing what it does
   *
   * @param p_chip - the GPIO chip's file
   * @param p_pin - the pin's number on that chip
   * @param p_instance - the driver that the exceptions name
   */
  gpio_line(std::string_view p_chip, hal::u32 p_pin, void const* p_instance);

  /// Make the pin an input with a pull resistor
  void make_input(hal::pin_resistor p_resistor);
  /// Make the pin an output, which starts at the level given
  void make_output(hal::pin_settings const& p_settings, bool p_high);
  /// Read the pin
  [[nodiscard]] bool level() const;
  /// Drive the pin, which must be an output
  void level(bool p_high);

private:
  /// Throw the exception that matches errno
  [[noreturn]] void throw_errno() const;

  open_file m_line;
  void const* m_instance;
};

// TODO(#15): Remove the warning below once this is tested on hardware.
/**
 * @brief An input pin on Linux, such as one on a Raspberry Pi's header
 *
 * @warning Not tested on hardware yet. It was only tested with pins that Linux
 * simulates.
 *
 * Usage:
 *
 * ```cpp
 * // A button between GPIO 27 and ground
 * hal::gnu_linux::input_pin button(
 *   "/dev/gpiochip0", 27, { .resistor = hal::pin_resistor::pull_up });
 *
 * bool const pressed = not button.level();
 * ```
 *
 * `gpioinfo`, from the `gpiod` package, lists the chips, their pins and what
 * uses each one. A pin's number is its place on the chip, which isn't its place
 * on a board's connector.
 *
 * Linux doesn't say when a chip has no pull resistors. It ignores the setting
 * instead.
 */
export class input_pin final : public hal::input_pin
{
public:
  /**
   * @brief Take a pin and make it an input
   *
   * Nothing else can use the pin until this object is destroyed.
   *
   * @param p_chip - the GPIO chip's file, such as "/dev/gpiochip0"
   * @param p_pin - the pin's number on that chip
   * @param p_settings - the pull resistor to start with
   * @throws hal::no_such_device - if there's no such file, or it isn't a GPIO
   * chip
   * @throws hal::argument_out_of_domain - if the chip has no pin with that
   * number
   * @throws hal::device_or_resource_busy - if something else uses the pin
   * @throws hal::operation_not_permitted - if this program isn't allowed to
   * open the chip
   * @throws hal::operation_not_supported - if the pin can't be an input
   */
  explicit input_pin(std::string_view p_chip,
                     hal::u32 p_pin,
                     hal::pin_settings const& p_settings = {});

private:
  /// Only uses the pull resistor: an input has no open drain mode
  void driver_configure(hal::pin_settings const& p_settings) override;
  /// @throws hal::not_connected - if the GPIO chip was unplugged
  bool driver_level() override;

  gpio_line m_line;
};

// TODO(#15): Remove the warning below once this is tested on hardware.
/**
 * @brief An output pin on Linux, such as one on a Raspberry Pi's header
 *
 * @warning Not tested on hardware yet. It was only tested with pins that Linux
 * simulates.
 *
 * Usage:
 *
 * ```cpp
 * hal::gnu_linux::output_pin led("/dev/gpiochip0", 17);
 * led.level(true);
 * ```
 *
 * See `hal::gnu_linux::input_pin` for how to find a pin's number.
 *
 * Making the driver and configuring it keep the pin's level, so a pin that's
 * high stays high. What the pin does once the driver is destroyed depends on
 * the chip: some keep the level, and others make the pin an input again.
 */
export class output_pin final : public hal::output_pin
{
public:
  /**
   * @brief Take a pin and make it an output
   *
   * Nothing else can use the pin until this object is destroyed.
   *
   * @param p_chip - the GPIO chip's file, such as "/dev/gpiochip0"
   * @param p_pin - the pin's number on that chip
   * @param p_settings - the pull resistor and open drain mode to start with
   * @throws hal::no_such_device - if there's no such file, or it isn't a GPIO
   * chip
   * @throws hal::argument_out_of_domain - if the chip has no pin with that
   * number
   * @throws hal::device_or_resource_busy - if something else uses the pin
   * @throws hal::operation_not_permitted - if this program isn't allowed to
   * open the chip
   * @throws hal::operation_not_supported - if the pin can't be an output
   */
  explicit output_pin(std::string_view p_chip,
                      hal::u32 p_pin,
                      hal::pin_settings const& p_settings = {});

private:
  void driver_configure(hal::pin_settings const& p_settings) override;
  /// @throws hal::not_connected - if the GPIO chip was unplugged
  bool driver_level() override;
  /// @throws hal::not_connected - if the GPIO chip was unplugged
  void driver_level(bool p_high) override;

  gpio_line m_line;
  /// The level it was last set to, which `driver_configure()` needs because
  /// Linux sets the level along with the configuration. Nothing else uses this:
  /// `level()` reads the pin itself, so it sees another device hold an open
  /// drain pin low.
  bool m_high;
};
}  // namespace hal::gnu_linux::inline v2
