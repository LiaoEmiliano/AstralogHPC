#pragma once

#include "astralog_config.hpp"
#include "astralog_data.hpp"
#include "astralog_io.hpp"
#include "astralog_pipeline.hpp"
#include "astralog_rules.hpp"
#include "astralog_system_initializer.hpp"
#include <memory>

namespace astralog {

/// Entry point for constructing a configured pipeline. Both variants return a
/// Pipeline* so callers can use the same interface regardless of strategy.
class PipelineFactory {
public:
  /// Returns a SequentialPipeline: streaming, constant memory, single-threaded
  /// evaluation. Used by main.cpp (astralog-seq).
  static std::unique_ptr<pipeline::Pipeline> create_sequential();

  /// Returns a ParallelPipeline: bulk input, OpenMP-parallelized validation and
  /// rule evaluation. Used by main_omp.cpp (astralog-omp).
  static std::unique_ptr<pipeline::Pipeline> create_parallel();
};

} // namespace astralog
