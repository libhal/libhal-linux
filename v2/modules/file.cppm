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

export module hal.gnu_linux:file;

import std;

import hal;

namespace hal::gnu_linux::inline v2 {
/// Owns an open file, and closes it when destroyed
class open_file
{
public:
  /**
   * @brief Open a device's file, such as "/dev/ttyUSB0"
   *
   * @param p_path - the file
   * @param p_flags - how to open it, from open()'s `O_*` constants
   * @param p_instance - the driver that the exceptions below name
   * @throws hal::no_such_device - if there's no such file
   * @throws hal::device_or_resource_busy - if another program has it to itself
   * @throws hal::operation_not_permitted - if this program isn't allowed to
   * open it
   * @throws hal::io_error - if it can't be opened for another reason
   */
  open_file(std::string_view p_path, int p_flags, void const* p_instance);
  /**
   * @brief Own a file that's already open
   *
   * @param p_descriptor - the open file, from a call such as eventfd()
   */
  explicit open_file(int p_descriptor);
  open_file(open_file const&) = delete;
  open_file& operator=(open_file const&) = delete;
  open_file(open_file&&) = delete;
  open_file& operator=(open_file&&) = delete;
  ~open_file();

  /// The open file, for calls such as read()
  [[nodiscard]] int descriptor() const;

private:
  int m_descriptor;
};
}  // namespace hal::gnu_linux::inline v2
