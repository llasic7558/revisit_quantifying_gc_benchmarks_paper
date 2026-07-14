#include "core/options.hpp"
#include "core/parameter_list.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using org::sunflow::core::Options;
using org::sunflow::core::ParameterList;
using org::sunflow::image::Color;
using org::sunflow::math::Matrix4;
using org::sunflow::math::Point2;
using org::sunflow::math::Point3;
using org::sunflow::math::Vector3;

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(float a, float b) {
    return std::fabs(a - b) < 1.0e-6f;
}

}  // namespace

int main() {
    ParameterList pl;
    pl.addString("name", "camera");
    pl.addInteger("samples", 16);
    pl.addBoolean("enabled", true);
    pl.addFloat("fov", 45.0f);
    pl.addColor("radiance", Color(0.25f, 0.5f, 1.0f));
    pl.addStringArray("plugins", {"a", "b"});
    pl.addIntegerArray("indices", {0, 2, 1});

    require(pl.getString("name", "x") == "camera", "string scalar");
    require(pl.getInt("samples", 0) == 16, "int scalar");
    require(pl.getBoolean("enabled", false), "bool scalar");
    require(close(pl.getFloat("fov", 0.0f), 45.0f), "float scalar");
    require(close(pl.getColor("radiance", Color()).getB(), 1.0f), "color scalar");
    require(pl.getStringArray("plugins", {}).size() == 2, "string array");
    require(pl.getIntArray("indices").size() == 3, "int array");
    require(pl.getString("missing", "default") == "default", "missing fallback");
    require(pl.getInt("name", 7) == 7, "wrong-type fallback");

    pl.addPoints("p", ParameterList::InterpolationType::None, {1.0f, 2.0f, 3.0f});
    pl.addVectors("v", ParameterList::InterpolationType::None, {4.0f, 5.0f, 6.0f});
    pl.addTexCoords("uv", ParameterList::InterpolationType::None, {0.25f, 0.75f});
    std::vector<float> matrixData(16, 0.0f);
    matrixData[0] = matrixData[5] = matrixData[10] = matrixData[15] = 1.0f;
    matrixData[3] = 9.0f;
    pl.addMatrices("m", ParameterList::InterpolationType::None, matrixData);

    Point3 p = pl.getPoint("p", Point3());
    Vector3 v = pl.getVector("v", Vector3());
    Point2 uv = pl.getTexCoord("uv", Point2());
    Matrix4 m = pl.getMatrix("m", Matrix4());
    require(close(p.x, 1.0f) && close(p.z, 3.0f), "point scalar");
    require(close(v.y, 5.0f), "vector scalar");
    require(close(uv.x, 0.25f) && close(uv.y, 0.75f), "texcoord scalar");
    require(close(m.at(0, 3), 9.0f), "matrix scalar");

    pl.addPoints("badPoint", ParameterList::InterpolationType::None, {1.0f, 2.0f});
    require(pl.getPoint("badPoint", Point3(7.0f, 8.0f, 9.0f)).x == 7.0f,
            "invalid point rejected");

    pl.setVertexCount(2);
    pl.setFaceCount(1);
    pl.setFaceVertexCount(3);
    pl.addVectors("normals", ParameterList::InterpolationType::Vertex,
                  {0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f});
    pl.addFloats("faceValue", ParameterList::InterpolationType::Face, {0.5f});
    pl.addTexCoords("uvs", ParameterList::InterpolationType::FaceVarying,
                    {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f});
    pl.addVectors("badNormals", ParameterList::InterpolationType::Vertex,
                  {0.0f, 1.0f, 0.0f});

    auto normals = pl.getVectorArray("normals");
    auto faceValue = pl.getFloatArray("faceValue");
    auto uvs = pl.getTexCoordArray("uvs");
    auto badNormals = pl.getVectorArray("badNormals");
    require(normals.interp == ParameterList::InterpolationType::Vertex &&
            normals.data.size() == 6, "vertex count validation");
    require(faceValue.interp == ParameterList::InterpolationType::Face &&
            faceValue.data.size() == 1, "face count validation");
    require(uvs.interp == ParameterList::InterpolationType::FaceVarying &&
            uvs.data.size() == 6, "face-varying count validation");
    require(badNormals.data.empty(), "mismatched vertex count rejected");

    Options opts;
    ParameterList update;
    update.addInteger("aa.min", -1);
    update.addInteger("aa.max", 1);
    require(opts.update(update, nullptr), "options update");
    update.clear(true);
    require(opts.getInt("aa.min", 0) == -1 && opts.getInt("aa.max", 0) == 1,
            "options copied values");

    return 0;
}
