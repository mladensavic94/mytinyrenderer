#include <fstream>
#include <sstream>
#include <iostream>
#include "model.h"

Model::Model(const std::string filename) {
    std::ifstream in(filename);
    if (!in.is_open()) {
        std::cerr << "can't open file " << filename << "\n";
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("v ", 0) == 0) {
            std::istringstream iss(line.substr(2));
            vec3 v;
            iss >> v.x >> v.y >> v.z;
            verts.push_back(v);
        } else if (line.rfind("f ", 0) == 0) {
            std::istringstream iss(line.substr(2));
            std::array<int,3> f{};
            std::array<int,3> f_norm{};
            int v, vt, vn;
            char slash1, slash2;
            int count = 0;
            while (count < 3 && iss >> v >> slash1 >> vt >> slash2 >> vn && slash1 == '/' && slash2 == '/') {
                f[count] = v - 1;
                f_norm[count] = vn - 1;
                count++;
            }
            if (count == 3) {
                facet_vrt.push_back(f);
                facet_norm.push_back(f_norm);
            }
        } else if (line.rfind("vn ", 0) == 0) {
            std::istringstream iss(line.substr(2));
            vec3 vn;
            iss >> vn.x >> vn.y >> vn.z;
            verts_norm.push_back(vn);
        }
    }
}

int Model::nverts() const { return verts.size(); }
int Model::nfaces() const { return facet_vrt.size(); }

vec3 Model::vert(const int i) const { return verts[i]; }
vec3 Model::normal(const int face, const int corner) const { return verts_norm[facet_norm[face][corner]]; }
std::array<int,3> Model::face(const int i) const { return facet_vrt[i]; }
