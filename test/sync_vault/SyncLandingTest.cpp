// A synced EPUB spot lands where it was read: the vault's short xpointer
// /body/DocFragment[N]/body/p[M] names the paragraph at the top of the page
// (M counts every <p> in the chapter), and the reader opens the page holding it.
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ChapterXPathResolver.h"
#include "SyncVault.h"

using SyncVault::landingPage;
using SyncVault::shortFormParagraph;
using SyncVault::trimXPointer;

namespace {
// 12 paragraphs, nested three wrappers deep in places, so a full KOReader path
// runs past 96 B and the p[] index inside a parent is not the chapter ordinal.
std::string chapter() {
  std::string x = "<html><body><div class=\"titlepage\"><h1>Chapter Nine</h1><p>Opening line.</p></div>";
  for (int d = 0; d < 3; ++d) {
    x += "<div class=\"part\"><section><article><div><blockquote><div>";
    for (int i = 0; i < 4; ++i) {
      x += "<p>Paragraph " + std::to_string(d) + "-" + std::to_string(i) +
           " has some words in it so it takes up a bit of room on the page.</p>";
    }
    x += "</div></blockquote></div></article></section></div>";
  }
  return x + "</body></html>";
}

std::shared_ptr<Epub> book() {
  std::vector<std::string> spine{"<html><body><p>Cover</p></body></html>", chapter()};
  return std::make_shared<Epub>(std::move(spine));
}

// A fixed layout: page k starts at visible offset starts[k]. Pages start mid-paragraph.
struct Layout {
  std::vector<uint32_t> starts;
  int pageFor(uint32_t offset) const {
    int p = 0;
    for (size_t i = 0; i < starts.size(); ++i)
      if (starts[i] <= offset) p = static_cast<int>(i);
    return p;
  }
  int count() const { return static_cast<int>(starts.size()); }
};

// 97 chars a page, so most pages start mid-paragraph; one page starts exactly at p[7].
Layout layout(const std::shared_ptr<Epub>& epub) {
  Layout l;
  for (uint32_t o = 0; o < 900; o += 97) l.starts.push_back(o);
  const auto p7 = ChapterXPathResolver::paragraphSpanForOrdinal(epub, 1, 7);
  if (p7) {
    l.starts.push_back(p7->start);
    std::sort(l.starts.begin(), l.starts.end());
    l.starts.erase(std::unique(l.starts.begin(), l.starts.end()), l.starts.end());
  }
  return l;
}

// The reader's write path: page top -> full path -> short form with the top paragraph.
std::string writeSpot(const std::shared_ptr<Epub>& epub, uint32_t pageTop) {
  const std::string full = ChapterXPathResolver::findXPathForVisibleTextOffset(epub, 1, pageTop);
  const uint16_t m = ChapterXPathResolver::paragraphOrdinalForVisibleTextOffset(epub, 1, pageTop);
  return full.size() > SyncVault::kMaxLocX ? trimXPointer(full, m) : full;
}

// The reader's open path for a short-form spot.
int landSpot(const std::shared_ptr<Epub>& epub, const Layout& l, const std::string& x, int hint) {
  std::optional<int> paraPage, nextPage;
  if (const int m = shortFormParagraph(x); m > 0) {
    if (const auto span = ChapterXPathResolver::paragraphSpanForOrdinal(epub, 1, static_cast<uint16_t>(m))) {
      paraPage = l.pageFor(span->start);
      if (span->nextStart) nextPage = l.pageFor(*span->nextStart);
    }
  }
  return landingPage(paraPage, nextPage, hint, l.count());
}
}  // namespace

TEST(SyncLanding, LongXPointerKeepsTheTopParagraph) {
  const auto epub = book();
  const uint32_t top = 600;  // inside a deeply nested paragraph
  const std::string full = ChapterXPathResolver::findXPathForVisibleTextOffset(epub, 1, top);
  ASSERT_GT(full.size(), SyncVault::kMaxLocX) << full;
  const uint16_t m = ChapterXPathResolver::paragraphOrdinalForVisibleTextOffset(epub, 1, top);
  ASSERT_GT(m, 4);  // not the p[] index inside its blockquote (1..4)
  const std::string shortX = writeSpot(epub, top);
  EXPECT_EQ(shortX, "/body/DocFragment[2]/body/p[" + std::to_string(m) + "]");
  EXPECT_EQ(shortFormParagraph(shortX), m);
  // Resolving p[M] gives back the very paragraph the page top sits in.
  const auto span = ChapterXPathResolver::paragraphSpanForOrdinal(epub, 1, m);
  ASSERT_TRUE(span);
  EXPECT_LE(span->start, top);
  ASSERT_TRUE(span->nextStart);
  EXPECT_GT(*span->nextStart, top);
  EXPECT_EQ(ChapterXPathResolver::paragraphOrdinalForVisibleTextOffset(epub, 1, span->start), m);
}

TEST(SyncLanding, RoundTripLandsOnTheSamePageInTheSameLayout) {
  const auto epub = book();
  const Layout l = layout(epub);
  int exactWithoutHint = 0;
  for (int page = 0; page < l.count(); ++page) {
    const std::string x = writeSpot(epub, l.starts[page]);
    if (shortFormParagraph(x) == 0) continue;  // short enough to keep the full path
    // With the pageInSection hint (same layout): the same page, every time.
    EXPECT_EQ(landSpot(epub, l, x, page), page) << x;
    // Without it: the page where that paragraph starts, never past the spot.
    const int noHint = landSpot(epub, l, x, 0);
    EXPECT_LE(noHint, page);
    EXPECT_GE(noHint, page - 1);
    exactWithoutHint += noHint == page;
  }
  EXPECT_GT(exactWithoutHint, 0);
}

TEST(SyncLanding, HintOutsideTheParagraphIsIgnored) {
  const auto epub = book();
  const Layout l = layout(epub);
  const std::string x = writeSpot(epub, l.starts[6]);
  ASSERT_GT(shortFormParagraph(x), 0);
  EXPECT_EQ(landSpot(epub, l, x, 0), landSpot(epub, l, x, l.count() - 1));
}

TEST(SyncLanding, MissingParagraphFallsBackToHintThenChapterStart) {
  const auto epub = book();
  const Layout l = layout(epub);
  const std::string gone = "/body/DocFragment[2]/body/p[400]";
  EXPECT_FALSE(ChapterXPathResolver::paragraphSpanForOrdinal(epub, 1, 400));
  EXPECT_EQ(landSpot(epub, l, gone, 4), 4);              // pageInSection
  EXPECT_EQ(landSpot(epub, l, gone, l.count() + 3), 0);  // hint out of range: chapter start
  EXPECT_EQ(landSpot(epub, l, gone, -1), 0);
  EXPECT_EQ(landingPage(std::nullopt, std::nullopt, 2, 0), 0);
}

TEST(SyncLanding, ShortFormParsingIsStrict) {
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[2]/body/p[7]"), 7);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[12]/body/p[65535]"), 65535);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[2]/body/p[0]"), 0);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[2]/body/div[3]/p[7]"), 0);  // a real path, not the short form
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[2]/body/p[7]/text().3"), 0);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[2]/body/p[x]"), 0);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[2]/body/p["), 0);
  EXPECT_EQ(shortFormParagraph(""), 0);
}

TEST(SyncLanding, ParagraphBeyondTheChapterHasNoSpan) {
  const auto epub = book();  // chapter 1 holds 13 paragraphs
  EXPECT_FALSE(ChapterXPathResolver::paragraphSpanForOrdinal(epub, 1, 0));
  EXPECT_FALSE(ChapterXPathResolver::paragraphSpanForOrdinal(epub, 1, 14));
  EXPECT_FALSE(ChapterXPathResolver::paragraphSpanForOrdinal(epub, 7, 1));  // no such chapter
  EXPECT_FALSE(ChapterXPathResolver::paragraphSpanForOrdinal(epub, -1, 1));
  const auto last = ChapterXPathResolver::paragraphSpanForOrdinal(epub, 1, 13);
  ASSERT_TRUE(last);
  EXPECT_FALSE(last->nextStart);  // the last paragraph runs to the end of the chapter
}
