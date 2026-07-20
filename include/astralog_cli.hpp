#pragma once

#include <stdexcept>
#include <string>

namespace astralog::cli {

/// Parsed command-line arguments.
struct Args {
  std::string sensors_path; ///< Path to the YAML sensor manifest (optional).
  std::string rules_path;   ///< Path to rules.json (required).
  std::string
      input_path; ///< Path to the input CSV or JSON-lines file (required).
};

/// Parses `--sensors <file> --rules <file> --input <file>` from argv.
/// A bare positional argument is treated as `--input` when input_path is unset.
/// @throws std::runtime_error on missing values or unknown flags.
inline Args parse(int argc, char *argv[]) {
  Args args;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto next = [&](const char *flag) {
      if (i + 1 >= argc) {
        throw std::runtime_error(std::string("Missing value for ") + flag);
      }
      return argv[++i];
    };
    if (arg == "--sensors") {
      args.sensors_path = next("--sensors");
    } else if (arg == "--rules") {
      args.rules_path = next("--rules");
    } else if (arg == "--input") {
      args.input_path = next("--input");
    } else if (!arg.empty() && arg[0] != '-' && args.input_path.empty()) {
      args.input_path = arg;
    } else {
      throw std::runtime_error("Unknown argument: " + arg);
    }
  }
  return args;
}

} // namespace astralog::cli
