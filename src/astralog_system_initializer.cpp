#include "astralog_system_initializer.hpp"

#include "astralog_rules.hpp"
#include <fstream>
#include <nlohmann/json.hpp>

namespace astralog {

std::vector<std::shared_ptr<rules::Rule>> SystemInitializer::loaded_rules_ = {};
sensors::SensorConfig SystemInitializer::sensor_config_ = {};

bool SystemInitializer::load_rules_config(const std::string &json_path) {
  std::ifstream in(json_path);
  if (!in) {
    return false;
  }

  nlohmann::json doc;
  try {
    in >> doc;
  } catch (const std::exception &) {
    return false;
  }

  if (!doc.is_array()) {
    return false;
  }

  loaded_rules_.clear();
  loaded_rules_.reserve(doc.size());
  for (const auto &entry : doc) {
    if (auto rule = rules::Rule::from_json(entry, loaded_rules_)) {
      loaded_rules_.push_back(std::move(rule));
    }
  }

  return true;
}

const std::vector<std::shared_ptr<rules::Rule>> &
SystemInitializer::loaded_rules() {
  return loaded_rules_;
}

const sensors::SensorConfig &SystemInitializer::sensor_config() {
  return sensor_config_;
}

} // namespace astralog
