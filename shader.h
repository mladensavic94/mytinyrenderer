#pragma once

#include <utility>
#include "matrix.h"
#include "tgaimage.h"

class Model;

struct IShader {
    virtual vec4 vertex(int face, int corner) = 0;
    virtual std::pair<bool,TGAColor> fragment(const vec3 bar) const = 0;
};

class GrayShader : public IShader {
    const Model &model;
    matrix4 projection;

public:
    GrayShader(const Model &model, const matrix4 &projection);
    vec4 vertex(int face, int corner) override;
    std::pair<bool,TGAColor> fragment(const vec3 bar) const override;
};