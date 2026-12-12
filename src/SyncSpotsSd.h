#pragma once

#include <SyncVault.h>

#include <memory>
#include <optional>
#include <string>

class Epub;
class GfxRenderer;

// Reader side of spots.jsonl (lib/SyncVault). Page turns only note the
// current spot in RAM; flush() writes it once, when the book closes (which
// also runs on the way to sleep), and only if the spot moved. Ready for the
// Bluetooth sync session to read.
namespace SyncSpotsSd {

// EPUB: the KOReader-style xpointer is worked out at flush time, so the Epub is
// held until then.
void noteEpub(const std::shared_ptr<Epub>& epub, int spine, int page, int pages, uint32_t offset, bool hasOffset,
              double pct);
// TXT and XTC: loc "page" only ("<page+1>/<count>").
void notePlain(const std::string& bookPath, int page, int pageCount, double pct);
// Writes the noted spot, if any. False only when a save was due and failed.
bool flush();
// This reader's device id and the spot it wrote last (what a session pushes).
bool loadLatestOwn(SyncVault::Spot& out, std::string& device);
// A spot from the phone: written to spots.jsonl only when further.
SyncVault::Merge applyRemote(const SyncVault::Spot& spot);
// Where an EPUB phone spot lands: its chapter plus the visible-text offsets of the
// paragraph (p[M]) it names. nullopt when the spot has no usable chapter or paragraph.
struct EpubLanding {
  int spine = 0;
  int hint = 0;  // pageInSection: only breaks ties between the pages p[M] spans
  uint32_t paraStart = 0;
  std::optional<uint32_t> nextParaStart;
};
std::optional<EpubLanding> resolveEpubLanding(const std::shared_ptr<Epub>& epub, const SyncVault::Spot& spot,
                                              GfxRenderer& renderer);
// Bumps each time a phone spot lands, so an open book re-checks once (no SD on page turns).
uint32_t remoteGen();
// A spot the phone wrote for this book that is further than localPct (one spots.jsonl read).
bool phoneAheadFor(const std::string& bookPath, double localPct, SyncVault::Spot& out);

}  // namespace SyncSpotsSd
