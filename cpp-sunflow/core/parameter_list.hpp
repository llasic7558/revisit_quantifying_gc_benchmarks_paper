#ifndef CPP_SUNFLOW_CORE_PARAMETER_LIST_HPP
#define CPP_SUNFLOW_CORE_PARAMETER_LIST_HPP

#include "../sunflow_types.hpp"
#include "../image/color.hpp"
#include "../math/matrix4.hpp"
#include "../math/point2.hpp"
#include "../math/point3.hpp"
#include "../math/vector3.hpp"

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace org { namespace sunflow { namespace core {

// Mirrors org.sunflow.core.ParameterList. It is the typed property bag used by
// SunflowAPI scene construction and RenderObject::update implementations.
class ParameterList {
public:
    enum class ParameterType {
        String,
        Int,
        Bool,
        Float,
        Point,
        Vector,
        Texcoord,
        Matrix,
        Color
    };

    enum class InterpolationType {
        None,
        Face,
        Vertex,
        FaceVarying
    };

    struct FloatParameter {
        InterpolationType interp;
        std::vector<float> data;

        FloatParameter();
        explicit FloatParameter(float value);
        FloatParameter(InterpolationType interp_, std::vector<float> data_);
    };

    ParameterList();

    void clear(bool showUnused);
    void setFaceCount(int numFaces);
    void setVertexCount(int numVerts);
    void setFaceVertexCount(int numFaceVerts);

    void addString(const std::string& name, const std::string& value);
    void addInteger(const std::string& name, int value);
    void addBoolean(const std::string& name, bool value);
    void addFloat(const std::string& name, float value);
    void addColor(const std::string& name, const image::Color& value);
    void addIntegerArray(const std::string& name, const std::vector<int>& array);
    void addStringArray(const std::string& name, const std::vector<std::string>& array);
    void addFloats(const std::string& name, InterpolationType interp, const std::vector<float>& data);
    void addPoints(const std::string& name, InterpolationType interp, const std::vector<float>& data);
    void addVectors(const std::string& name, InterpolationType interp, const std::vector<float>& data);
    void addTexCoords(const std::string& name, InterpolationType interp, const std::vector<float>& data);
    void addMatrices(const std::string& name, InterpolationType interp, const std::vector<float>& data);

    std::string getString(const std::string& name, const std::string& defaultValue);
    std::vector<std::string> getStringArray(const std::string& name, const std::vector<std::string>& defaultValue);
    int getInt(const std::string& name, int defaultValue);
    std::vector<int> getIntArray(const std::string& name);
    bool getBoolean(const std::string& name, bool defaultValue);
    float getFloat(const std::string& name, float defaultValue);
    image::Color getColor(const std::string& name, const image::Color& defaultValue);
    math::Point3 getPoint(const std::string& name, const math::Point3& defaultValue);
    math::Vector3 getVector(const std::string& name, const math::Vector3& defaultValue);
    math::Point2 getTexCoord(const std::string& name, const math::Point2& defaultValue);
    math::Matrix4 getMatrix(const std::string& name, const math::Matrix4& defaultValue);

    FloatParameter getFloatArray(const std::string& name);
    FloatParameter getPointArray(const std::string& name);
    FloatParameter getVectorArray(const std::string& name);
    FloatParameter getTexCoordArray(const std::string& name);
    FloatParameter getMatrixArray(const std::string& name);
    bool hasParameter(const std::string& name) const;

protected:
    struct Parameter {
        using Value = std::variant<
            std::vector<std::string>,
            std::vector<int>,
            bool,
            std::vector<float>,
            image::Color>;

        ParameterType type;
        InterpolationType interp;
        Value value;
        bool checked;

        explicit Parameter(const std::string& value_);
        explicit Parameter(int value_);
        explicit Parameter(bool value_);
        explicit Parameter(float value_);
        explicit Parameter(const std::vector<int>& array);
        explicit Parameter(const std::vector<std::string>& array);
        explicit Parameter(const image::Color& color);
        Parameter(ParameterType type_, InterpolationType interp_, const std::vector<float>& data);

        int size() const;
        void check();
        std::string toString() const;
    };

    std::unordered_map<std::string, Parameter> parameters_;

    void copyFrom(ParameterList& source);
    void markAllChecked();

private:
    int numVerts_;
    int numFaces_;
    int numFaceVerts_;

    void add(const std::string& name, const Parameter& param);
    bool isValidParameter(const std::string& name, ParameterType type, InterpolationType interp,
                          int requestedSize, Parameter* p);
    FloatParameter getFloatParameter(const std::string& name, ParameterType type, Parameter* p);
};

}}}  // namespace org::sunflow::core

#endif
