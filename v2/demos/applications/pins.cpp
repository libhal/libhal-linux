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

  hal::gnu_linux::install_waiter_provider();

  hal::gnu_linux::output_pin output(
    p_arguments[1], static_cast<hal::u32>(std::stoul(p_arguments[2])));
  hal::gnu_linux::input_pin input(
    p_arguments[1], static_cast<hal::u32>(std::stoul(p_arguments[3])));

  bool level = false;
  while (true) {
    output.level(level);
    hal::sleep_for(500ms);
    std::println("output: {}, input: {}", level, input.level());
    level = not level;
  }
}
