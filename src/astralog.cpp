#include "astralog.hpp"
#include "astralog_pipeline.hpp"

namespace astralog {

std::unique_ptr<pipeline::Pipeline> PipelineFactory::create_sequential() {
  return std::make_unique<pipeline::SequentialPipeline>();
}

std::unique_ptr<pipeline::Pipeline> PipelineFactory::create_parallel() {
  return std::make_unique<pipeline::ParallelPipeline>();
}

} // namespace astralog
