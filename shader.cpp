#include "shader.h"
#include "model.h"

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
