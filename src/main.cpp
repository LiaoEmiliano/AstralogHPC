#include "astralog.hpp"
#include "astralog_cli.hpp"
#include "astralog_config.hpp"
#include "astralog_input.hpp"
#include "astralog_system_initializer.hpp"
#include <iostream>
#include <string>

int main(int argc, char *argv[]) {
  try {
    const auto args = astralog::cli::parse(argc, argv);

    if (args.rules_path.empty() ||
        !astralog::SystemInitializer::load_rules_config(args.rules_path)) {
      std::cerr << "Error: Invalid or missing rules file.\n";
      return 1;
    }
    if (args.input_path.empty()) {
      std::cerr << "Error: No input CSV file provided.\n";
      return 1;
    }

    auto pipeline = astralog::PipelineFactory::create_sequential();
    pipeline->initialize(args.sensors_path, args.rules_path,
                         astralog::config::DEFAULT_OUTPUT_VALID,
                         astralog::config::DEFAULT_OUTPUT_ANOMALIES);

    for (const auto &rule : astralog::SystemInitializer::loaded_rules()) {
      pipeline->add_rule(rule);
    }

    astralog::input::CsvFileSource(args.input_path)
        .for_each([&](const std::string &packet) {
          pipeline->process_packet(packet);
        });

    pipeline->flush();
    return 0;

  } catch (const std::exception &e) {
    std::cerr << "Fatal error: " << e.what() << "\n";
    return 2;
  }
}
