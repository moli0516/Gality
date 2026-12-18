#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

// ============================================================================
// NineSliceGeometry — pure geometry core for nine-slice sprites.
// No SFML / window dependency: returns quads with pixel positions and UVs.
// ============================================================================
enum class NineSliceMode {
    Stretch,
    Tile
};

inline bool parseNineSliceMode(const std::string& value, NineSliceMode& out) {
    if (value == "stretch") {
        out = NineSliceMode::Stretch;
        return true;
    }
    if (value == "tile") {
        out = NineSliceMode::Tile;
        return true;
    }
    return false;
}

inline const char* nineSliceModeToString(NineSliceMode mode) {
    return mode == NineSliceMode::Tile ? "tile" : "stretch";
}

enum class NineSliceRegion {
    TopLeft,
    Top,
    TopRight,
    Left,
    Center,
    Right,
    BottomLeft,
    Bottom,
    BottomRight
};

struct NineSliceParams {
    float textureWidth = 0.0f;
    float textureHeight = 0.0f;

    float left = 0.0f;
    float right = 0.0f;
    float top = 0.0f;
    float bottom = 0.0f;

    float targetWidth = 0.0f;
    float targetHeight = 0.0f;
    float posX = 0.0f;
    float posY = 0.0f;

    float pixelScale = 1.0f;
    bool pixelSnap = true;
    bool halfTexelInset = true;
    NineSliceMode edgeMode = NineSliceMode::Stretch;
    NineSliceMode centerMode = NineSliceMode::Stretch;
};

struct NineSliceQuad {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    // Normalized UV coordinates inside the texture (0..1).
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;

    NineSliceRegion region = NineSliceRegion::Center;
};

struct NineSliceResult {
    std::vector<NineSliceQuad> quads;

    // Real drawn bounds (after border clamping/scaling and pixel snapping).
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    // Effective texture-space borders after clamping to the texture size.
    float effectiveLeft = 0.0f;
    float effectiveRight = 0.0f;
    float effectiveTop = 0.0f;
    float effectiveBottom = 0.0f;

    bool bordersClamped = false;
    bool targetBordersScaled = false;
    std::string warning;
};

namespace nine_slice_detail {

inline float clampFloat(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline std::vector<float> tileBoundaries(float start, float end, float period, bool snap) {
    std::vector<float> out;
    if (!(end > start)) return out;
    out.push_back(start);
    if (!(period > 1e-5f)) {
        out.push_back(end);
        return out;
    }

    const double span = static_cast<double>(end - start);
    double countD = std::ceil(span / static_cast<double>(period) - 1e-6);
    if (!(countD >= 1.0)) countD = 1.0;
    if (countD > 4096.0) {
        out.push_back(end);
        return out;
    }

    const int count = static_cast<int>(countD);
    for (int i = 1; i < count; ++i) {
        const double raw = static_cast<double>(start) + static_cast<double>(period) * i;
        const float b = snap ? static_cast<float>(std::round(raw)) : static_cast<float>(raw);
        if (b > out.back() + 1e-4f && b < end - 1e-4f) {
            out.push_back(b);
        }
    }

    if (end > out.back() + 1e-6f) {
        out.push_back(end);
    } else {
        out.back() = end;
    }
    return out;
}

struct TexRect {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

inline void addQuad(NineSliceResult& result,
                    float dx, float dy, float dw, float dh,
                    const TexRect& tex,
                    float textureWidth, float textureHeight,
                    bool halfTexelInset,
                    NineSliceRegion region) {
    if (!(dw > 0.0f) || !(dh > 0.0f)) return;
    if (!(textureWidth > 0.0f) || !(textureHeight > 0.0f)) return;
    if (tex.x1 < tex.x0 || tex.y1 < tex.y0) return;

    float u0 = tex.x0 / textureWidth;
    float u1 = tex.x1 / textureWidth;
    float v0 = tex.y0 / textureHeight;
    float v1 = tex.y1 / textureHeight;

    if (halfTexelInset) {
        const float halfU = 0.5f / textureWidth;
        const float halfV = 0.5f / textureHeight;
        if ((u1 - u0) * textureWidth > 1.0f) {
            u0 += halfU;
            u1 -= halfU;
        }
        if ((v1 - v0) * textureHeight > 1.0f) {
            v0 += halfV;
            v1 -= halfV;
        }
    }

    u0 = clampFloat(u0, 0.0f, 1.0f);
    u1 = clampFloat(u1, 0.0f, 1.0f);
    v0 = clampFloat(v0, 0.0f, 1.0f);
    v1 = clampFloat(v1, 0.0f, 1.0f);
    if (u1 < u0 || v1 < v0) return;

    NineSliceQuad q;
    q.x = dx;
    q.y = dy;
    q.width = dw;
    q.height = dh;
    q.u0 = u0;
    q.v0 = v0;
    q.u1 = u1;
    q.v1 = v1;
    q.region = region;
    result.quads.push_back(q);
}

inline void addHorizontalTileRow(NineSliceResult& result,
                                 float destX0, float destX1,
                                 float destY0, float destY1,
                                 const TexRect& tex,
                                 NineSliceMode mode,
                                 float pixelScale,
                                 bool snap,
                                 bool halfTexelInset,
                                 float textureWidth, float textureHeight,
                                 NineSliceRegion region) {
    if (!(destX1 > destX0) || !(destY1 > destY0)) return;
    if (tex.x1 < tex.x0 || tex.y1 < tex.y0) return;

    const float period = (tex.x1 - tex.x0) * pixelScale;
    if (mode == NineSliceMode::Stretch || !(period > 1e-5f)) {
        addQuad(result, destX0, destY0, destX1 - destX0, destY1 - destY0,
                tex, textureWidth, textureHeight, halfTexelInset, region);
        return;
    }

    const auto bx = tileBoundaries(destX0, destX1, period, snap);
    for (std::size_t i = 0; i + 1 < bx.size(); ++i) {
        const float xa = bx[i];
        const float xb = bx[i + 1];
        if (!(xb > xa)) continue;
        const float fraction = clampFloat((xb - xa) / period, 0.0f, 1.0f);
        TexRect clipped = tex;
        clipped.x1 = tex.x0 + (tex.x1 - tex.x0) * fraction;
        addQuad(result, xa, destY0, xb - xa, destY1 - destY0,
                clipped, textureWidth, textureHeight, halfTexelInset, region);
    }
}

inline void addVerticalTileColumn(NineSliceResult& result,
                                  float destX0, float destX1,
                                  float destY0, float destY1,
                                  const TexRect& tex,
                                  NineSliceMode mode,
                                  float pixelScale,
                                  bool snap,
                                  bool halfTexelInset,
                                  float textureWidth, float textureHeight,
                                  NineSliceRegion region) {
    if (!(destX1 > destX0) || !(destY1 > destY0)) return;
    if (tex.x1 < tex.x0 || tex.y1 < tex.y0) return;

    const float period = (tex.y1 - tex.y0) * pixelScale;
    if (mode == NineSliceMode::Stretch || !(period > 1e-5f)) {
        addQuad(result, destX0, destY0, destX1 - destX0, destY1 - destY0,
                tex, textureWidth, textureHeight, halfTexelInset, region);
        return;
    }

    const auto by = tileBoundaries(destY0, destY1, period, snap);
    for (std::size_t i = 0; i + 1 < by.size(); ++i) {
        const float ya = by[i];
        const float yb = by[i + 1];
        if (!(yb > ya)) continue;
        const float fraction = clampFloat((yb - ya) / period, 0.0f, 1.0f);
        TexRect clipped = tex;
        clipped.y1 = tex.y0 + (tex.y1 - tex.y0) * fraction;
        addQuad(result, destX0, ya, destX1 - destX0, yb - ya,
                clipped, textureWidth, textureHeight, halfTexelInset, region);
    }
}

inline void addCenterTiled(NineSliceResult& result,
                           float destX0, float destX1,
                           float destY0, float destY1,
                           const TexRect& tex,
                           NineSliceMode mode,
                           float pixelScale,
                           bool snap,
                           bool halfTexelInset,
                           float textureWidth, float textureHeight) {
    if (!(destX1 > destX0) || !(destY1 > destY0)) return;
    if (tex.x1 < tex.x0 || tex.y1 < tex.y0) return;

    const float periodX = (tex.x1 - tex.x0) * pixelScale;
    const float periodY = (tex.y1 - tex.y0) * pixelScale;
    if (mode == NineSliceMode::Stretch || !(periodX > 1e-5f) || !(periodY > 1e-5f)) {
        addQuad(result, destX0, destY0, destX1 - destX0, destY1 - destY0,
                tex, textureWidth, textureHeight, halfTexelInset, NineSliceRegion::Center);
        return;
    }

    const auto bx = tileBoundaries(destX0, destX1, periodX, snap);
    const auto by = tileBoundaries(destY0, destY1, periodY, snap);
    for (std::size_t iy = 0; iy + 1 < by.size(); ++iy) {
        const float ya = by[iy];
        const float yb = by[iy + 1];
        if (!(yb > ya)) continue;
        const float fractionY = clampFloat((yb - ya) / periodY, 0.0f, 1.0f);
        for (std::size_t ix = 0; ix + 1 < bx.size(); ++ix) {
            const float xa = bx[ix];
            const float xb = bx[ix + 1];
            if (!(xb > xa)) continue;
            const float fractionX = clampFloat((xb - xa) / periodX, 0.0f, 1.0f);
            TexRect clipped = tex;
            clipped.x1 = tex.x0 + (tex.x1 - tex.x0) * fractionX;
            clipped.y1 = tex.y0 + (tex.y1 - tex.y0) * fractionY;
            addQuad(result, xa, ya, xb - xa, yb - ya,
                    clipped, textureWidth, textureHeight, halfTexelInset,
                    NineSliceRegion::Center);
        }
    }
}

} // namespace nine_slice_detail

inline NineSliceResult buildNineSliceGeometry(const NineSliceParams& params) {
    using namespace nine_slice_detail;

    NineSliceResult result;
    const float tw = params.textureWidth;
    const float th = params.textureHeight;
    if (!(tw > 0.0f) || !(th > 0.0f)) {
        result.warning = "texture has zero size";
        return result;
    }

    float l = std::max(0.0f, params.left);
    float r = std::max(0.0f, params.right);
    float t = std::max(0.0f, params.top);
    float b = std::max(0.0f, params.bottom);

    if (l + r > tw) {
        const float sum = l + r;
        const float factor = (sum > 0.0f) ? (tw / sum) : 0.0f;
        l *= factor;
        r *= factor;
        result.bordersClamped = true;
    }
    if (t + b > th) {
        const float sum = t + b;
        const float factor = (sum > 0.0f) ? (th / sum) : 0.0f;
        t *= factor;
        b *= factor;
        result.bordersClamped = true;
    }
    if (result.bordersClamped) {
        result.warning = "nine-slice borders exceed texture size; clamped";
    }

    result.effectiveLeft = l;
    result.effectiveRight = r;
    result.effectiveTop = t;
    result.effectiveBottom = b;

    const float pixelScale = (params.pixelScale > 0.0f) ? params.pixelScale : 1.0f;
    const float targetW = std::max(0.0f, params.targetWidth);
    const float targetH = std::max(0.0f, params.targetHeight);

    float screenL = l * pixelScale;
    float screenR = r * pixelScale;
    float screenT = t * pixelScale;
    float screenB = b * pixelScale;

    if (targetW > 0.0f && screenL + screenR > targetW) {
        const float factor = targetW / (screenL + screenR);
        screenL *= factor;
        screenR *= factor;
        result.targetBordersScaled = true;
    }
    if (targetH > 0.0f && screenT + screenB > targetH) {
        const float factor = targetH / (screenT + screenB);
        screenT *= factor;
        screenB *= factor;
        result.targetBordersScaled = true;
    }
    if (targetW <= 0.0f) {
        screenL = 0.0f;
        screenR = 0.0f;
    }
    if (targetH <= 0.0f) {
        screenT = 0.0f;
        screenB = 0.0f;
    }

    const float rawX0 = params.posX;
    const float rawX1 = params.posX + screenL;
    const float rawX2 = params.posX + targetW - screenR;
    const float rawX3 = params.posX + targetW;
    const float rawY0 = params.posY;
    const float rawY1 = params.posY + screenT;
    const float rawY2 = params.posY + targetH - screenB;
    const float rawY3 = params.posY + targetH;

    float x0 = rawX0, x1 = rawX1, x2 = rawX2, x3 = rawX3;
    float y0 = rawY0, y1 = rawY1, y2 = rawY2, y3 = rawY3;

    if (params.pixelSnap) {
        x0 = std::round(rawX0);
        x3 = std::round(rawX3);
        if (x3 < x0) x3 = x0;
        x1 = clampFloat(std::round(rawX1), x0, x3);
        x2 = clampFloat(std::round(rawX2), x1, x3);

        y0 = std::round(rawY0);
        y3 = std::round(rawY3);
        if (y3 < y0) y3 = y0;
        y1 = clampFloat(std::round(rawY1), y0, y3);
        y2 = clampFloat(std::round(rawY2), y1, y3);
    }

    result.x = x0;
    result.y = y0;
    result.width = x3 - x0;
    result.height = y3 - y0;

    const float cw = std::max(0.0f, tw - l - r);
    const float ch = std::max(0.0f, th - t - b);

    const TexRect tl{0.0f, 0.0f, l, t};
    const TexRect top{l, 0.0f, l + cw, t};
    const TexRect tr{l + cw, 0.0f, tw, t};
    const TexRect left{0.0f, t, l, t + ch};
    const TexRect center{l, t, l + cw, t + ch};
    const TexRect right{l + cw, t, tw, t + ch};
    const TexRect bl{0.0f, t + ch, l, th};
    const TexRect bottom{l, t + ch, l + cw, th};
    const TexRect br{l + cw, t + ch, tw, th};

    const float destLeftW = x1 - x0;
    const float destRightW = x3 - x2;
    const float destTopH = y1 - y0;
    const float destBottomH = y3 - y2;
    // Corners (never stretched beyond their border size).
    addQuad(result, x0, y0, destLeftW, destTopH, tl, tw, th, params.halfTexelInset, NineSliceRegion::TopLeft);
    addQuad(result, x2, y0, destRightW, destTopH, tr, tw, th, params.halfTexelInset, NineSliceRegion::TopRight);
    addQuad(result, x0, y2, destLeftW, destBottomH, bl, tw, th, params.halfTexelInset, NineSliceRegion::BottomLeft);
    addQuad(result, x2, y2, destRightW, destBottomH, br, tw, th, params.halfTexelInset, NineSliceRegion::BottomRight);

    // Edges.
    addHorizontalTileRow(result, x1, x2, y0, y1, top, params.edgeMode, pixelScale,
                         params.pixelSnap, params.halfTexelInset, tw, th, NineSliceRegion::Top);
    addHorizontalTileRow(result, x1, x2, y2, y3, bottom, params.edgeMode, pixelScale,
                         params.pixelSnap, params.halfTexelInset, tw, th, NineSliceRegion::Bottom);
    addVerticalTileColumn(result, x0, x1, y1, y2, left, params.edgeMode, pixelScale,
                          params.pixelSnap, params.halfTexelInset, tw, th, NineSliceRegion::Left);
    addVerticalTileColumn(result, x2, x3, y1, y2, right, params.edgeMode, pixelScale,
                          params.pixelSnap, params.halfTexelInset, tw, th, NineSliceRegion::Right);

    // Center.
    addCenterTiled(result, x1, x2, y1, y2, center, params.centerMode, pixelScale,
                   params.pixelSnap, params.halfTexelInset, tw, th);

    return result;
}
