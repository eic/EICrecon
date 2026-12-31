
#pragma once

#include <JANA/JEvent.h>
#include <JANA/JEventProcessor.h>
#include <podio/Writer.h>
#include <spdlog/logger.h>
#include <cstddef>
#include <memory>
#include <mutex>
#include <ranges>
#include <regex>
#include <set>
#include <string>
#include <vector>

class JEventProcessorPODIO : public JEventProcessor {

public:
  JEventProcessorPODIO();
  virtual ~JEventProcessorPODIO() = default;

  void Init() override;
  void Process(const std::shared_ptr<const JEvent>& event) override;
  void Finish() override;

  void FindCollectionsToWrite(const std::shared_ptr<const JEvent>& event);

  struct CollectionMatch {
    std::vector<std::string> matched;            // matching and not excluded, in sorted order
    std::vector<std::string> unmatched_patterns; // patterns that match no collection
  };
  // Match collection names against regex patterns in one pass
  static CollectionMatch MatchCollections(const std::set<std::string>& collections,
                                          const std::set<std::string>& patterns,
                                          const std::set<std::string>& excluded) {
    std::vector<std::regex> regexes(patterns.begin(), patterns.end());
    std::vector<bool> used(regexes.size(), false);

    CollectionMatch result;
    for (const auto& c : collections) {
      bool matched = false;
      for (auto&& [regex, regex_used] : std::views::zip(regexes, used)) {
        // once c matched, only patterns that matched nothing yet need testing
        if (matched && regex_used) {
          continue;
        }
        if (std::regex_match(c, regex)) {
          matched    = true;
          regex_used = true;
        }
      }
      if (matched && !excluded.contains(c)) {
        result.matched.push_back(c);
      }
    }

    std::size_t i = 0;
    for (const auto& p : patterns) {
      if (!used[i++]) {
        result.unmatched_patterns.push_back(p);
      }
    }
    return result;
  }

protected:
  /// Create a writer for the given output file and lowercase backend name using the configured
  /// compression
  podio::Writer MakeWriter(const std::string& output_file, const std::string& backend_lower) const;

  /// Propagate all non-"events" frames from any JEventSourcePODIO input source(s)
  /// to the output file.
  void PropagateNonEventCategories();

public:
  std::unique_ptr<podio::Writer> m_writer;
  std::mutex m_mutex;
  std::once_flag m_is_first_event;
  std::shared_ptr<spdlog::logger> m_log;

  std::string m_output_file          = "podio_output.root";
  std::string m_output_file_copy_dir = "";
  std::string m_output_backend       = "root";
  int m_output_compression           = -1;            // negative means writer default
  std::set<std::string> m_output_collections;         // config. parameter
  std::set<std::string> m_output_exclude_collections; // config. parameter
  std::vector<std::string> m_collections_to_write;    // derived from above config. parameters
  bool m_collections_to_write_pruned{false};          // guarded by m_mutex
  std::vector<std::string> m_collections_to_print;
};
