#pragma once

#include <filesystem>
#include <string>

namespace astralog::test {

inline std::string test_data_dir() {
#ifdef ASTRALOG_TEST_DATA_DIR
  return ASTRALOG_TEST_DATA_DIR;
#else
  return (std::filesystem::path(__FILE__).parent_path().parent_path() / "data")
      .lexically_normal()
      .string();
#endif
}

inline std::string example_data_dir() {
#ifdef ASTRALOG_EXAMPLE_DATA_DIR
  return ASTRALOG_EXAMPLE_DATA_DIR;
#else
  return (std::filesystem::path(__FILE__)
              .parent_path()
              .parent_path()
              .parent_path() /
          "example_data")
      .lexically_normal()
      .string();
#endif
}

inline std::string test_data_file(const std::string &name) {
  return test_data_dir() + "/" + name;
}

inline std::string example_data_file(const std::string &name) {
  return example_data_dir() + "/" + name;
}

} // namespace astralog::test
