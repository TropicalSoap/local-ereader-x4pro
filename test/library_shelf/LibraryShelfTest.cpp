#include <gtest/gtest.h>

#include <vector>

#include "util/LibraryShelf.h"

TEST(LibraryShelfTest, SidecarNames) {
  EXPECT_TRUE(isHighlightSidecarName("Meditations.highlights.md"));
  EXPECT_TRUE(isHighlightSidecarName("Meditations.highlights.JSON"));
  EXPECT_FALSE(isHighlightSidecarName("Meditations.epub"));
  EXPECT_FALSE(isHighlightSidecarName("notes.md"));
  EXPECT_EQ(sidecarBookStem("Meditations.highlights.md"), "Meditations");
  EXPECT_EQ(sidecarBookStem("Meditations.highlights.json"), "Meditations");
  EXPECT_TRUE(sidecarBookStem("notes.md").empty());
}

TEST(LibraryShelfTest, LooseBooksAreShelfable) {
  EXPECT_TRUE(isLooseBookName("Carl.epub"));
  EXPECT_TRUE(isLooseBookName("Notes.TXT"));
  EXPECT_TRUE(isLooseBookName("Notes.md"));
  EXPECT_TRUE(isLooseBookName("Comic.xtch"));
  EXPECT_FALSE(isLooseBookName("Carl.highlights.md"));
  EXPECT_FALSE(isLooseBookName("cover.png"));
  EXPECT_FALSE(isLooseBookName(""));
  EXPECT_FALSE(isLooseBookName("crash_report.txt"));
  EXPECT_FALSE(isLooseBookName("crash_report.prev.txt"));
  EXPECT_FALSE(isLooseBookName("crash_report (2).txt"));
  EXPECT_TRUE(isLooseBookName("The Crash.txt"));
}

TEST(LibraryShelfTest, ShelfNameAvoidsCollision) {
  const std::vector<std::string> taken = {"Carl.epub", "Carl (2).epub"};
  EXPECT_EQ(shelfFileName("Odyssey.epub", taken), "Odyssey.epub");
  EXPECT_EQ(shelfFileName("Carl.epub", taken), "Carl (3).epub");
}

// A shelved book's cache folder is renamed under its own prefix (lib/Epub, lib/Xtc/Xtc.h, lib/Txt/Txt.cpp).
TEST(LibraryShelfTest, CachePrefixFollowsTheExtension) {
  EXPECT_STREQ(shelfCachePrefix("/Carl.epub"), "epub_");
  EXPECT_STREQ(shelfCachePrefix("/Carl.EPUB"), "epub_");
  EXPECT_STREQ(shelfCachePrefix("/Comic.xtc"), "xtc_");
  EXPECT_STREQ(shelfCachePrefix("/Comic.xtch"), "xtc_");
  EXPECT_STREQ(shelfCachePrefix("/Comic.XTCH"), "xtc_");
  EXPECT_STREQ(shelfCachePrefix("/Notes.txt"), "txt_");
  EXPECT_STREQ(shelfCachePrefix("/Notes.TXT"), "txt_");
  EXPECT_STREQ(shelfCachePrefix("/Notes.md"), "txt_");
  EXPECT_STREQ(shelfCachePrefix("/Notes.MD"), "txt_");
}

TEST(LibraryShelfTest, EveryShelfableNameGetsItsOwnCacheFolder) {
  for (const char* name : {"A.epub", "A.xtc", "A.xtch", "A.txt", "A.md"}) {
    ASSERT_TRUE(isLooseBookName(name)) << name;
    const std::string from = std::string("/") + name;
    const std::string to = std::string("/Books/") + name;
    const std::string prefix = shelfCachePrefix(from);
    EXPECT_EQ(shelfCacheDir(from).rfind("/.crosspoint/" + prefix, 0), 0u) << name;
    EXPECT_EQ(shelfCacheDir(to).rfind("/.crosspoint/" + prefix, 0), 0u) << name;
    EXPECT_NE(shelfCacheDir(from), shelfCacheDir(to)) << name;
  }
}

TEST(LibraryShelfTest, CacheFolderHashesTheFullPath) {
  const std::string path = "/Books/Carl.txt";
  EXPECT_EQ(shelfCacheDir(path), "/.crosspoint/txt_" + std::to_string(std::hash<std::string>{}(path)));
}
