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
#include <unistd.h>

module hal.gnu_linux;

import std;

import hal;

import :file;

namespace hal::gnu_linux::inline v2 {
open_file::open_file(std::string_view p_path,
                     int p_flags,
                     void const* p_instance)
{
  // open() needs a null character after the path, which a string_view may not
  // have, so this makes a copy that has one.
  //
  // The copy is an exception to libhal's rule on memory. Normally, memory is
  // only allocated during startup and never freed, but this is freed when the
  // constructor returns. That's fine on a computer, which has plenty of memory.
  std::string const path(p_path);
  m_descriptor = ::open(path.c_str(), p_flags);
  if (m_descriptor < 0) {
    switch (errno) {
      case ENOENT:
      case ENXIO:
      case ENODEV:
      case EISDIR:
        throw hal::no_such_device(0, p_instance);
      case EBUSY:
        throw hal::device_or_resource_busy(p_instance);
      case EACCES:
      case EPERM:
        throw hal::operation_not_permitted(p_instance);
      default:
        throw hal::io_error(p_instance);
    }
  }
}

open_file::open_file(int p_descriptor)
  : m_descriptor(p_descriptor)
{
}

open_file::~open_file()
{
  ::close(m_descriptor);
}

int open_file::descriptor() const
{
  return m_descriptor;
}
}  // namespace hal::gnu_linux::inline v2
