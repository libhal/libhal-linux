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

import std;

import hal;
import hal.gnu_linux;

namespace {
/// Read a pin's number from an argument. Returns nothing if the argument isn't
/// a number, or doesn't fit.
std::optional<hal::u32> parse_pin(std::string_view p_argument)
{
  hal::u32 pin = 0;
  auto const* const end = p_argument.data() + p_argument.size();
  auto const result = std::from_chars(p_argument.data(), end, pin);
  if ((std::to_underlying(result.ec) != 0) or (result.ptr != end)) {
    return std::nullopt;
  }
  return pin;
}
}  // namespace

/// Turns an output pin on and off every half second, and prints the level of
/// an input pin. With a wire between them, the levels match.
int main(int p_argument_count, char const** p_arguments)
{
  using namespace std::chrono_literals;

  if (p_argument_count != 4) {
    std::println("usage: pins <chip> <output pin> <input pin>, such as "
                 "/dev/gpiochip0 17 27");
    return 1;
  }

  auto const output_number = parse_pin(p_arguments[2]);
  auto const input_number = parse_pin(p_arguments[3]);
  if (not output_number or not input_number) {
    std::println("The pins must be numbers, such as 17");
    return 1;
  }

  hal::gnu_linux::install_waiter_provider();

  hal::gnu_linux::output_pin output(p_arguments[1], *output_number);
  hal::gnu_linux::input_pin input(p_arguments[1], *input_number);

  bool level = false;
  while (true) {
    output.level(level);
    hal::sleep_for(500ms);
    std::println("output: {}, input: {}", level, input.level());
    level = not level;
  }
}
