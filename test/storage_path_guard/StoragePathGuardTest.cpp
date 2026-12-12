#include <gtest/gtest.h>

#include "BookmarkUtil.h"
#include "HighlightUtil.h"
#include "OpdsMediaType.h"
#include "StoragePathGuard.h"
#include "Utf8.h"

TEST(StoragePathGuard, RootIsOpen) { EXPECT_FALSE(isProtectedStoragePath("/")); }

TEST(StoragePathGuard, OrdinaryBookIsOpen) { EXPECT_FALSE(isProtectedStoragePath("/Books/moby.epub")); }

TEST(StoragePathGuard, HiddenDirBlocksNestedFile) {
  EXPECT_TRUE(isProtectedStoragePath("/.crosspoint/wifi.json"));
  EXPECT_TRUE(isProtectedStoragePath("/.crosspoint"));
}

TEST(StoragePathGuard, LastSegmentAloneIsNotEnough) {
  EXPECT_FALSE(isProtectedStorageSegment("wifi.json"));
  EXPECT_TRUE(isProtectedStoragePath("/.crosspoint/wifi.json"));
}

TEST(StoragePathGuard, NamedSystemFolder) {
  EXPECT_TRUE(isProtectedStoragePath("/System Volume Information/foo"));
  EXPECT_TRUE(isProtectedStoragePath("/XTCache/bar"));
}

TEST(OpdsMediaType, PlainEpubZip) { EXPECT_TRUE(opdsTypeIsEpubZip("application/epub+zip")); }

TEST(OpdsMediaType, TypeWithParameters) { EXPECT_TRUE(opdsTypeIsEpubZip("application/epub+zip; charset=utf-8")); }

TEST(OpdsMediaType, OtherTypesRejected) {
  EXPECT_FALSE(opdsTypeIsEpubZip("application/atom+xml"));
  EXPECT_FALSE(opdsTypeIsEpubZip("application/epub+zip-extra"));
  EXPECT_FALSE(opdsTypeIsEpubZip(nullptr));
}

TEST(BookmarkPath, LeadingSlashIsOptional) {
  EXPECT_EQ(BookmarkUtil::getBookmarkPath("/Books/a.epub"), BookmarkUtil::getBookmarkPath("Books/a.epub"));
}

TEST(BookmarkPath, NestedPathDoesNotShareAFlatName) {
  EXPECT_NE(BookmarkUtil::getBookmarkPath("/Books/a/b.epub"), BookmarkUtil::getBookmarkPath("/Books/a_b.epub"));
  EXPECT_NE(BookmarkUtil::getBookmarkPath("/Books/a/b.epub"), BookmarkUtil::getLegacyBookmarkPath("/Books/a/b.epub"));
}

TEST(HighlightPath, LeadingSlashIsOptional) {
  EXPECT_EQ(HighlightUtil::getCanonicalPath("/Books/a.epub"), HighlightUtil::getCanonicalPath("Books/a.epub"));
}

TEST(HighlightPath, NestedPathDoesNotShareAFlatName) {
  EXPECT_NE(HighlightUtil::getCanonicalPath("/Books/a/b.epub"), HighlightUtil::getCanonicalPath("/Books/a_b.epub"));
  EXPECT_EQ(HighlightUtil::getLegacyCanonicalPath("/Books/a/b.epub"),
            HighlightUtil::getLegacyCanonicalPath("/Books/a_b.epub"));
}

TEST(Utf8AdvanceOne, KeepsCjkCodepointTogether) {
  const char k[] = "\xE6\x97\xA5\xE6\x9C\xAC";  // 日本
  EXPECT_EQ(utf8AdvanceOne(k, sizeof(k) - 1), 3u);
}

TEST(Utf8AdvanceOne, AsciiIsOneByte) { EXPECT_EQ(utf8AdvanceOne("Hello", 5), 1u); }
