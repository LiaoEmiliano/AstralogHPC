#pragma once

#include <functional>
#include <string>
#include <vector>

namespace astralog::input {

/// Callback type invoked once per JSON packet string.
using PacketHandler = std::function<void(const std::string &)>;

/// Abstract input source. Callers use for_each() for streaming (sequential
/// pipeline) or read_all() for bulk loading (parallel pipeline).
class InputSource {
public:
  virtual ~InputSource() = default;

  /// Invokes @p handler once per JSON packet string in input order.
  virtual void for_each(const PacketHandler &handler) = 0;

  /// Default implementation collects for_each() results into a vector.
  /// Subclasses may override for a more efficient bulk path.
  /// @return All packets in input order.
  virtual std::vector<std::string> read_all();
};

/// Reads a CSV file (timestamp,sensor_id,value,priority header + data rows)
/// and converts each data row to a JSON packet string for the pipeline.
class CsvFileSource : public InputSource {
public:
  /// @param filepath Path to the input CSV file.
  explicit CsvFileSource(std::string filepath);

  /// Streams rows one-by-one, converting each to JSON on the fly.
  void for_each(const PacketHandler &handler) override;

  /// Reads all rows up-front, then converts them to JSON in parallel via
  /// OpenMP. Used by main_omp.cpp (parallel pipeline) via process_batch().
  std::vector<std::string> read_all() override;

private:
  std::string filepath_;
};

/// Reads a newline-delimited JSON file and emits each line verbatim.
/// @note Not used by either production main; available for testing and future
/// JSON-over-socket ingestion paths.
class JsonLinesSource : public InputSource {
public:
  /// @param filepath Path to the .jsonl input file.
  explicit JsonLinesSource(std::string filepath);

  /// Emits each non-blank line of the file to @p handler unchanged.
  void for_each(const PacketHandler &handler) override;

private:
  std::string filepath_;
};

} // namespace astralog::input
