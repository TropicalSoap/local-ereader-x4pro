#pragma once

#include <Epub/Page.h>

#include <cstddef>
#include <string>
#include <vector>

class GfxRenderer;

// Invert saved quote spans on a laid-out page. Whole-page quotes invert the
// body text; drag quotes invert the matching words.
namespace HighlightPaint {
void drawQuotes(GfxRenderer& renderer, const Page& page, int fontId, int marginLeft, int marginTop,
                const std::vector<std::string>& quotes);
int quoteAt(const GfxRenderer& renderer, const Page& page, int fontId, int marginLeft, int marginTop,
            const std::string* const* quotes, size_t quoteCount, int x, int y);
}  // namespace HighlightPaint
