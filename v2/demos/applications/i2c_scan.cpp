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

/// Prints the address of every device on an I2C bus. It reads one byte from
/// each address, which a few devices take as a command.
int main(int p_argument_count, char const** p_arguments)
{
  if (p_argument_count != 2) {
    std::println("usage: i2c_scan <bus>, such as /dev/i2c-1");
    return 1;
  }

  hal::gnu_linux::i2c bus(p_arguments[1]);

  // I2C reserves the addresses outside of this range
  constexpr hal::byte first = 0x08;
  constexpr hal::byte last = 0x77;
  for (hal::byte address = first; address <= last; address++) {
    std::array<hal::byte, 1> data{};
    try {
      bus.transaction(address, {}, { data });
      std::println("0x{:02X}", address);
    } catch (hal::no_such_device const&) {
      continue;
    }
  }
}
