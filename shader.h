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

struct PhongParams {
    float ambient = 0.3f;
    float diffuse = 0.4f;
    float specular = 0.9f;
    float shininess = 35.f;
};

class PhongShader : public IShader {
    const Model &model;
    matrix4 model_view;
    matrix4 perspective;
    vec3 light;
    bool has_light = false;
    PhongParams params;
    int current_face = -1;
    vec4 view_positions[3];
    TGAColor face_color;

public:
    PhongShader(const Model &model, const matrix4 &model_view, const matrix4 &perspective, vec3 light, PhongParams params = {});
    vec4 vertex(int face, int corner) override;
    std::pair<bool,TGAColor> fragment(const vec3 bar) const override;
};