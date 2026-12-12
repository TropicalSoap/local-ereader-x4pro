#pragma once

#include <Epub.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

class ChapterXPathResolver {
 public:
  /**
   * Resolve the Nth paragraph in a spine item to its real XHTML ancestry path.
   *
   * Returns a KOReader-compatible path like:
   * /body/DocFragment[8]/body/div[2]/section[1]/p[4]
   *
   * An empty string means parsing failed or the paragraph index was not found.
   */
  static std::string findXPathForParagraph(const std::shared_ptr<Epub>& epub, int spineIndex, uint16_t paragraphIndex);

  /**
   * Resolve a zero-based visible-codepoint offset in a spine item to its real
   * XHTML ancestry path plus text-node offset.
   *
   * Returns a KOReader-compatible path like:
   * /body/DocFragment[8]/body/div[2]/section[1]/p[4]/text()[1].0
   *
   * An empty string means parsing failed or the offset did not resolve inside
   * paragraph/list-item text.
   */
  static std::string findXPathForVisibleTextOffset(const std::shared_ptr<Epub>& epub, int spineIndex,
                                                   uint32_t visibleTextOffset);

  /**
   * Resolve intra-spine progress to a real XHTML ancestry path plus text offset.
   *
   * Returns a KOReader-compatible path like:
   * /body/DocFragment[8]/body/div[2]/section[1]/p[4]/text().96
   *
   * An empty string means parsing failed or the location could not be resolved.
   */
  static std::string findXPathForProgress(const std::shared_ptr<Epub>& epub, int spineIndex, float intraSpineProgress);

  // Sync vault short form /body/DocFragment[N]/body/p[M]: M counts every <p>
  // in the chapter body in document order (1-based), at any depth.

  /**
   * M of the <p> holding a zero-based visible offset (for a page start: the
   * paragraph at the top of the page). Outside any <p> it is the last <p>
   * started before the offset. 0 when unresolved.
   */
  static uint16_t paragraphOrdinalForVisibleTextOffset(const std::shared_ptr<Epub>& epub, int spineIndex,
                                                       uint32_t visibleTextOffset);

  struct ParagraphSpan {
    uint32_t start = 0;                 // visible offset where <p> M starts
    std::optional<uint32_t> nextStart;  // where <p> M+1 starts, if there is one
  };
  /** Where <p> number `ordinal` starts in the chapter; nullopt if the chapter has fewer. */
  static std::optional<ParagraphSpan> paragraphSpanForOrdinal(const std::shared_ptr<Epub>& epub, int spineIndex,
                                                              uint16_t ordinal);
};
