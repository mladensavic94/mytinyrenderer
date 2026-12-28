#include "shader.h"
#include "model.h"

#include <algorithm>
#include <cmath>

const TGAColor gray = TGAColor{80,80,80};

GrayShader::GrayShader(const Model &model, const matrix4 &projection)
    : model(model), projection(projection) {}

vec4 GrayShader::vertex(int face, int corner) {
    const vec3 v = model.vert(model.face(face)[corner]);
    return projection * vec4{v.x, v.y, v.z, 1};
}

std::pair<bool,TGAColor> GrayShader::fragment(vec3) const {
    return {false, gray};
}

PhongShader::PhongShader(const Model &model, const matrix4 &model_view, const matrix4 &perspective, vec3 light)
    : model(model), model_view(model_view), perspective(perspective),
      light(normalized((model_view * vec4{light.x, light.y, light.z, 0}).xyz())) {}

vec4 PhongShader::vertex(int face, int corner) {
    if (face != current_face) {
        current_face = face;
        const auto indices = model.face(face);
        for (int i = 0; i < 3; ++i) {
            const vec3 v = model.vert(indices[i]);
            view_positions[i] = model_view * vec4{v.x, v.y, v.z, 1};
        }

        const vec3 a = view_positions[0].xyz();
        const vec3 normal = cross(view_positions[1].xyz() - a, view_positions[2].xyz() - a);
        const float length = norm(normal);
        float brightness = .3f; // ambient
        if (length > 0.f) {
            const vec3 n = normal / length;
            const float facing = n * light;
            const float diffuse = std::max(0.f, facing);
            const vec3 reflection = n * (2.f * facing) - light;
            // The lesson approximates the view direction as +Z in view space.
            const float specular = std::pow(std::max(0.f, reflection.z), 35.f);
            brightness += .4f * diffuse + .9f * specular;
        }
        const auto shade = static_cast<std::uint8_t>(255.f * std::min(1.f, brightness));
        face_color = TGAColor{shade,shade,shade,255};
    }
    return perspective * view_positions[corner];
}

std::pair<bool,TGAColor> PhongShader::fragment(vec3) const {
    return {false, face_color};
}
