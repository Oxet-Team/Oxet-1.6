#include "letters.h"
#include "gl_2d.h"

#include <algorithm>
#include <map>
#include <utility>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
std::map<std::pair<std::string, int>, letters::Written> g_written;   // text that is ready to draw, by its size
HGLRC g_context;
}

letters::Words letters::Write(const std::string &text, int tall) {
    Words out;
    std::wstring wide(text.size() + 1, L'\0');
    wide.resize(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size())));
    const HDC dc = CreateCompatibleDC(nullptr);
    const HFONT font = CreateFontW(tall, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Verdana");
    const HGDIOBJ oldFont = SelectObject(dc, font);
    SIZE is{};
    GetTextExtentPoint32W(dc, wide.c_str(), static_cast<int>(wide.size()), &is);
    out.width = std::clamp<int>(is.cx + 2, 1, 4096); out.height = std::clamp<int>(is.cy, 1, 256);
    out.ink.assign(static_cast<size_t>(out.width) * out.height, 0);
    BITMAPINFO info{{sizeof(BITMAPINFOHEADER), out.width, -out.height, 1, 32}};
    DWORD *ink = nullptr;
    const HBITMAP picture = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void **>(&ink), nullptr, 0);
    if (picture && ink) {
        const HGDIOBJ oldPicture = SelectObject(dc, picture);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 0, 0, wide.c_str(), static_cast<int>(wide.size()));
        GdiFlush();
        for (size_t i = 0; i < out.ink.size(); i++) out.ink[i] = static_cast<uint8_t>(ink[i] >> 8);
        SelectObject(dc, oldPicture);
    }
    if (picture) DeleteObject(picture);
    SelectObject(dc, oldFont);
    DeleteObject(font); DeleteDC(dc);
    return out;
}

int letters::Width(const std::string &text, int tall) {
    static std::map<std::pair<std::string, int>, int> known;
    if (known.size() > 4096) known.clear();
    const auto [at, made] = known.try_emplace({text, tall});
    if (made) at->second = Write(text, tall).width - 2;   // without the room for its shadow
    return at->second;
}

void letters::Prepare(HGLRC context) {
    if (context != g_context) { g_context = context; g_written.clear(); }   // a new one has none of our text in it
    // A full scoreboard alone can need 250.
    if (g_written.size() > 768) { for (const auto &w : g_written) gl.glDeleteTextures(1, &w.second.texture); g_written.clear(); }
}

const letters::Written &letters::Ready(const std::string &text, int tall) {
    const auto [at, made] = g_written.try_emplace({text, tall});
    Written &w = at->second;
    if (!made) return w;
    const Words words = Write(text, tall);
    w.width = words.width; w.height = words.height;
    gl.glGenTextures(1, &w.texture);
    gl2d::SmoothTexture(w.texture);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_INTENSITY8, w.width, w.height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, words.ink.data());
    return w;
}

void letters::Draw(const Written &w, float x, float y, float shadow, hud::Colour c) {
    gl.glBindTexture(GL_TEXTURE_2D, w.texture);
    gl.glBegin(GL_QUADS);
    for (const float away : {shadow, 0.f}) {   // the shadow first
        const float x0 = x + away, y0 = y + away, x1 = x0 + w.width, y1 = y0 + w.height;
        if (away > 0) gl.glColor4f(0, 0, 0, c.a); else gl.glColor4f(c.r / 255 * c.a, c.g / 255 * c.a, c.b / 255 * c.a, c.a);
        gl.glTexCoord2f(0, 0); gl.glVertex2f(x0, y0); gl.glTexCoord2f(1, 0); gl.glVertex2f(x1, y0);
        gl.glTexCoord2f(1, 1); gl.glVertex2f(x1, y1); gl.glTexCoord2f(0, 1); gl.glVertex2f(x0, y1);
    }
    gl.glEnd();
}
