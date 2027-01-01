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

#include <boost/ut.hpp>

import std;

import hal;
import hal.gnu_linux;

// Everything else needs an I2C bus
int main()
{
  using namespace boost::ut;

  "a path with no bus throws"_test = []() {
    // Exercise + Verify
    expect(throws<hal::no_such_device>(
      []() { hal::gnu_linux::i2c("/dev/i2c-missing"); }));
  };

  "a file that isn't a bus throws"_test = []() {
    // Exercise + Verify
    expect(
      throws<hal::no_such_device>([]() { hal::gnu_linux::i2c("/dev/null"); }));
  };

  "a clock rate of 0 throws"_test = []() {
    // Exercise + Verify
    expect(throws<hal::argument_out_of_domain>([]() {
      hal::gnu_linux::i2c("/dev/null",
                          { .clock_rate = 0 * mp_units::si::hertz });
    }));
  };
}
