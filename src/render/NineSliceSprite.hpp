#pragma once
#include <SFML/Graphics.hpp>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_set>
#include "NineSliceGeometry.hpp"

// ============================================================================
// NineSliceSprite — renders a nine-slice image as one sf::VertexArray.
// Geometry is rebuilt lazily only when inputs change.
// ============================================================================
class NineSliceSprite {
private:
    std::shared_ptr<sf::Texture> texture;
    NineSliceParams params;
    std::string texturePath;
    sf::Color tint{255, 255, 255, 255};

    bool initialized = false;
    mutable bool dirty = true;
    mutable sf::VertexArray vertices{sf::PrimitiveType::Triangles};
    mutable NineSliceResult geometry;
    mutable sf::FloatRect drawnBounds;

    inline static std::unordered_set<std::string> warnedKeys;

    void warnOnce(const std::string& message) const {
        std::string key = texturePath;
        if (key.empty()) {
            key = "texture@0x" + std::to_string(reinterpret_cast<std::uintptr_t>(texture.get()));
        }
        if (warnedKeys.insert(key).second) {
            std::cerr << "[NineSliceSprite] " << key << ": " << message << std::endl;
        }
    }

    void applyTintToVertices() {
        if (dirty) return;
        const std::size_t count = vertices.getVertexCount();
        for (std::size_t i = 0; i < count; ++i) {
            vertices[i].color = tint;
        }
    }

    void ensureBuilt() const {
        if (!dirty) return;
        dirty = false;
        geometry = NineSliceResult{};
        vertices.clear();
        drawnBounds = sf::FloatRect(sf::Vector2f(params.posX, params.posY),
                                    sf::Vector2f(0.0f, 0.0f));

        if (!initialized || !texture) return;

        geometry = buildNineSliceGeometry(params);
        if (!geometry.warning.empty()) {
            warnOnce(geometry.warning);
        }
        drawnBounds = sf::FloatRect(
            sf::Vector2f(geometry.x, geometry.y),
            sf::Vector2f(geometry.width, geometry.height));

        if (geometry.quads.empty()) return;

        // SFML 3's default RenderStates coordinate type is Pixels.
        const float texW = params.textureWidth;
        const float texH = params.textureHeight;
        vertices.resize(geometry.quads.size() * 6);
        std::size_t vi = 0;
        for (const auto& q : geometry.quads) {
            const float x0 = q.x;
            const float y0 = q.y;
            const float x1 = q.x + q.width;
            const float y1 = q.y + q.height;

            const sf::Vector2f p00(x0, y0);
            const sf::Vector2f p10(x1, y0);
            const sf::Vector2f p11(x1, y1);
            const sf::Vector2f p01(x0, y1);
            const sf::Vector2f uv00(q.u0 * texW, q.v0 * texH);
            const sf::Vector2f uv10(q.u1 * texW, q.v0 * texH);
            const sf::Vector2f uv11(q.u1 * texW, q.v1 * texH);
            const sf::Vector2f uv01(q.u0 * texW, q.v1 * texH);

            vertices[vi++] = sf::Vertex{p00, tint, uv00};
            vertices[vi++] = sf::Vertex{p01, tint, uv01};
            vertices[vi++] = sf::Vertex{p11, tint, uv11};
            vertices[vi++] = sf::Vertex{p00, tint, uv00};
            vertices[vi++] = sf::Vertex{p11, tint, uv11};
            vertices[vi++] = sf::Vertex{p10, tint, uv10};
        }
    }

public:
    NineSliceSprite() = default;

    // ------------------------------------------------------------------------
    // Texture / borders
    // ------------------------------------------------------------------------
    void setTexture(std::shared_ptr<sf::Texture> tex,
                    float left, float right, float top, float bottom,
                    const std::string& path = "") {
        bool changed = (texture != tex) ||
                       (params.left != left) ||
                       (params.right != right) ||
                       (params.top != top) ||
                       (params.bottom != bottom) ||
                       (texturePath != path);

        texture = std::move(tex);
        params.left = left;
        params.right = right;
        params.top = top;
        params.bottom = bottom;
        texturePath = path;

        if (texture) {
            const auto size = texture->getSize();
            const float tw = static_cast<float>(size.x);
            const float th = static_cast<float>(size.y);
            if (params.textureWidth != tw || params.textureHeight != th) {
                params.textureWidth = tw;
                params.textureHeight = th;
                changed = true;
            }
        }

        const bool nowInitialized = (texture != nullptr);
        if (initialized != nowInitialized) {
            initialized = nowInitialized;
            changed = true;
        }
        if (changed) dirty = true;
    }

    void setEdgeMode(NineSliceMode mode) {
        if (params.edgeMode != mode) {
            params.edgeMode = mode;
            dirty = true;
        }
    }

    void setCenterMode(NineSliceMode mode) {
        if (params.centerMode != mode) {
            params.centerMode = mode;
            dirty = true;
        }
    }

    void setModes(NineSliceMode edge, NineSliceMode center) {
        setEdgeMode(edge);
        setCenterMode(center);
    }

    void setPixelSnap(bool enabled) {
        if (params.pixelSnap != enabled) {
            params.pixelSnap = enabled;
            dirty = true;
        }
    }

    void setHalfTexelInset(bool enabled) {
        if (params.halfTexelInset != enabled) {
            params.halfTexelInset = enabled;
            dirty = true;
        }
    }

    void setPixelScale(float scale) {
        const float clamped = (scale > 0.0f) ? scale : 1.0f;
        if (std::abs(params.pixelScale - clamped) > 1e-6f) {
            params.pixelScale = clamped;
            dirty = true;
        }
    }

    void setOptions(const std::string& edgeMode, const std::string& centerMode,
                    bool pixelSnap, float pixelScale) {
        NineSliceMode edge = NineSliceMode::Stretch;
        NineSliceMode center = NineSliceMode::Stretch;
        if (!parseNineSliceMode(edgeMode, edge)) edge = NineSliceMode::Stretch;
        if (!parseNineSliceMode(centerMode, center)) center = NineSliceMode::Stretch;
        setModes(edge, center);
        setPixelSnap(pixelSnap);
        setPixelScale(pixelScale);
    }

    // ------------------------------------------------------------------------
    // Size / position
    // ------------------------------------------------------------------------
    void setSize(sf::Vector2f size) {
        if (params.targetWidth != size.x || params.targetHeight != size.y) {
            params.targetWidth = size.x;
            params.targetHeight = size.y;
            dirty = true;
        }
    }

    void setSize(float width, float height) {
        setSize(sf::Vector2f(width, height));
    }

    void setPosition(sf::Vector2f pos) {
        if (params.posX != pos.x || params.posY != pos.y) {
            params.posX = pos.x;
            params.posY = pos.y;
            dirty = true;
        }
    }

    void setPosition(float x, float y) {
        setPosition(sf::Vector2f(x, y));
    }

    // ------------------------------------------------------------------------
    // Tint
    // ------------------------------------------------------------------------
    void setColor(sf::Color color) {
        tint = color;
        applyTintToVertices();
    }

    void setAlpha(std::uint8_t alpha) {
        tint.a = alpha;
        applyTintToVertices();
    }

    // ------------------------------------------------------------------------
    // Drawing / queries
    // ------------------------------------------------------------------------
    void draw(sf::RenderTarget& target) const {
        ensureBuilt();
        if (!initialized || !texture || vertices.getVertexCount() == 0) return;
        sf::RenderStates states;
        states.texture = texture.get();
        target.draw(vertices, states);
    }

    sf::FloatRect getGlobalBounds() const {
        ensureBuilt();
        return drawnBounds;
    }

    bool isInitialized() const { return initialized; }
};
