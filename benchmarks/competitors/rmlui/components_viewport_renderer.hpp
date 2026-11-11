#pragma once

#include <RmlUi/Core.h>
#include <RmlUi_Renderer_GL2.h>
#include <algorithm>
#include <memory>

class ViewportRenderer final : public RenderInterface_GL2 {
    struct Geometry {
        Rml::CompiledGeometryHandle backend = 0;
        float left, top, right, bottom;
    };
    int width_ = 0, height_ = 0;
    bool transformed_ = false;

public:
    void SetViewport(int width, int height) {
        width_ = width;
        height_ = height;
        RenderInterface_GL2::SetViewport(width, height);
    }

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                               Rml::Span<const int> indices) override {
        if (vertices.empty() || indices.empty())
            return 0;
        auto geometry = std::make_unique<Geometry>();
        geometry->left = geometry->right = vertices[0].position.x;
        geometry->top = geometry->bottom = vertices[0].position.y;
        for (const auto& vertex : vertices) {
            geometry->left = std::min(geometry->left, vertex.position.x);
            geometry->top = std::min(geometry->top, vertex.position.y);
            geometry->right = std::max(geometry->right, vertex.position.x);
            geometry->bottom = std::max(geometry->bottom, vertex.position.y);
        }
        geometry->backend = RenderInterface_GL2::CompileGeometry(vertices, indices);
        if (!geometry->backend)
            return 0;
        return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry.release());
    }

    void ReleaseGeometry(Rml::CompiledGeometryHandle handle) override {
        std::unique_ptr<Geometry> geometry(reinterpret_cast<Geometry*>(handle));
        if (geometry)
            RenderInterface_GL2::ReleaseGeometry(geometry->backend);
    }

    void RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation, Rml::TextureHandle texture) override {
        const auto* geometry = reinterpret_cast<const Geometry*>(handle);
        if (!geometry)
            return;
        if (!transformed_ && width_ > 0 && height_ > 0 &&
            (geometry->right + translation.x < 0 || geometry->bottom + translation.y < 0 ||
             geometry->left + translation.x > width_ || geometry->top + translation.y > height_))
            return;
        RenderInterface_GL2::RenderGeometry(geometry->backend, translation, texture);
    }

    void SetTransform(const Rml::Matrix4f* transform) override {
        transformed_ = transform != nullptr;
        RenderInterface_GL2::SetTransform(transform);
    }
};
