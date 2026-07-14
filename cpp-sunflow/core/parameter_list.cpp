#include "parameter_list.hpp"

#include <iostream>
#include <sstream>

namespace org { namespace sunflow { namespace core {

namespace {

const char* typeName(ParameterList::ParameterType type) {
    switch (type) {
        case ParameterList::ParameterType::String:   return "string";
        case ParameterList::ParameterType::Int:      return "int";
        case ParameterList::ParameterType::Bool:     return "bool";
        case ParameterList::ParameterType::Float:    return "float";
        case ParameterList::ParameterType::Point:    return "point";
        case ParameterList::ParameterType::Vector:   return "vector";
        case ParameterList::ParameterType::Texcoord: return "texcoord";
        case ParameterList::ParameterType::Matrix:   return "matrix";
        case ParameterList::ParameterType::Color:    return "color";
    }
    return "unknown";
}

const char* interpName(ParameterList::InterpolationType interp) {
    switch (interp) {
        case ParameterList::InterpolationType::None:        return "none";
        case ParameterList::InterpolationType::Face:        return "face";
        case ParameterList::InterpolationType::Vertex:      return "vertex";
        case ParameterList::InterpolationType::FaceVarying: return "facevarying";
    }
    return "unknown";
}

bool divisibleBy(const std::vector<float>& data, int count) {
    return !data.empty() && data.size() % static_cast<std::size_t>(count) == 0;
}

}  // namespace

ParameterList::FloatParameter::FloatParameter()
    : interp(InterpolationType::None), data() {}

ParameterList::FloatParameter::FloatParameter(float value)
    : interp(InterpolationType::None), data{value} {}

ParameterList::FloatParameter::FloatParameter(InterpolationType interp_, std::vector<float> data_)
    : interp(interp_), data(std::move(data_)) {}

ParameterList::Parameter::Parameter(const std::string& value_)
    : type(ParameterType::String), interp(InterpolationType::None),
      value(std::vector<std::string>{value_}), checked(false) {}

ParameterList::Parameter::Parameter(int value_)
    : type(ParameterType::Int), interp(InterpolationType::None),
      value(std::vector<int>{value_}), checked(false) {}

ParameterList::Parameter::Parameter(bool value_)
    : type(ParameterType::Bool), interp(InterpolationType::None),
      value(value_), checked(false) {}

ParameterList::Parameter::Parameter(float value_)
    : type(ParameterType::Float), interp(InterpolationType::None),
      value(std::vector<float>{value_}), checked(false) {}

ParameterList::Parameter::Parameter(const std::vector<int>& array)
    : type(ParameterType::Int), interp(InterpolationType::None),
      value(array), checked(false) {}

ParameterList::Parameter::Parameter(const std::vector<std::string>& array)
    : type(ParameterType::String), interp(InterpolationType::None),
      value(array), checked(false) {}

ParameterList::Parameter::Parameter(const image::Color& color)
    : type(ParameterType::Color), interp(InterpolationType::None),
      value(color), checked(false) {}

ParameterList::Parameter::Parameter(ParameterType type_, InterpolationType interp_,
                                    const std::vector<float>& data)
    : type(type_), interp(interp_), value(data), checked(false) {}

int ParameterList::Parameter::size() const {
    switch (type) {
        case ParameterType::String:
            return static_cast<int>(std::get<std::vector<std::string>>(value).size());
        case ParameterType::Int:
            return static_cast<int>(std::get<std::vector<int>>(value).size());
        case ParameterType::Bool:
            return 1;
        case ParameterType::Float:
            return static_cast<int>(std::get<std::vector<float>>(value).size());
        case ParameterType::Point:
        case ParameterType::Vector:
            return static_cast<int>(std::get<std::vector<float>>(value).size() / 3);
        case ParameterType::Texcoord:
            return static_cast<int>(std::get<std::vector<float>>(value).size() / 2);
        case ParameterType::Matrix:
            return static_cast<int>(std::get<std::vector<float>>(value).size() / 16);
        case ParameterType::Color:
            return 1;
    }
    return -1;
}

void ParameterList::Parameter::check() {
    checked = true;
}

std::string ParameterList::Parameter::toString() const {
    std::ostringstream out;
    if (interp != InterpolationType::None) {
        out << interpName(interp) << " ";
    }
    out << typeName(type) << "[" << size() << "]";
    return out.str();
}

ParameterList::ParameterList()
    : parameters_(), numVerts_(0), numFaces_(0), numFaceVerts_(0) {}

void ParameterList::clear(bool showUnused) {
    if (showUnused) {
        for (const auto& entry : parameters_) {
            if (!entry.second.checked) {
                std::cerr << "Unused parameter: " << entry.first << " - "
                          << entry.second.toString() << "\n";
            }
        }
    }
    parameters_.clear();
    numVerts_ = numFaces_ = numFaceVerts_ = 0;
}

void ParameterList::setFaceCount(int numFaces) {
    numFaces_ = numFaces;
}

void ParameterList::setVertexCount(int numVerts) {
    numVerts_ = numVerts;
}

void ParameterList::setFaceVertexCount(int numFaceVerts) {
    numFaceVerts_ = numFaceVerts;
}

void ParameterList::addString(const std::string& name, const std::string& value) {
    add(name, Parameter(value));
}

void ParameterList::addInteger(const std::string& name, int value) {
    add(name, Parameter(value));
}

void ParameterList::addBoolean(const std::string& name, bool value) {
    add(name, Parameter(value));
}

void ParameterList::addFloat(const std::string& name, float value) {
    add(name, Parameter(value));
}

void ParameterList::addColor(const std::string& name, const image::Color& value) {
    add(name, Parameter(value));
}

void ParameterList::addIntegerArray(const std::string& name, const std::vector<int>& array) {
    add(name, Parameter(array));
}

void ParameterList::addStringArray(const std::string& name, const std::vector<std::string>& array) {
    add(name, Parameter(array));
}

void ParameterList::addFloats(const std::string& name, InterpolationType interp,
                              const std::vector<float>& data) {
    add(name, Parameter(ParameterType::Float, interp, data));
}

void ParameterList::addPoints(const std::string& name, InterpolationType interp,
                              const std::vector<float>& data) {
    if (!divisibleBy(data, 3)) {
        std::cerr << "Cannot create point parameter " << name << " -- invalid data length\n";
        return;
    }
    add(name, Parameter(ParameterType::Point, interp, data));
}

void ParameterList::addVectors(const std::string& name, InterpolationType interp,
                               const std::vector<float>& data) {
    if (!divisibleBy(data, 3)) {
        std::cerr << "Cannot create vector parameter " << name << " -- invalid data length\n";
        return;
    }
    add(name, Parameter(ParameterType::Vector, interp, data));
}

void ParameterList::addTexCoords(const std::string& name, InterpolationType interp,
                                 const std::vector<float>& data) {
    if (!divisibleBy(data, 2)) {
        std::cerr << "Cannot create texcoord parameter " << name << " -- invalid data length\n";
        return;
    }
    add(name, Parameter(ParameterType::Texcoord, interp, data));
}

void ParameterList::addMatrices(const std::string& name, InterpolationType interp,
                                const std::vector<float>& data) {
    if (!divisibleBy(data, 16)) {
        std::cerr << "Cannot create matrix parameter " << name << " -- invalid data length\n";
        return;
    }
    add(name, Parameter(ParameterType::Matrix, interp, data));
}

std::string ParameterList::getString(const std::string& name, const std::string& defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::String, InterpolationType::None, 1, &it->second)) {
        return std::get<std::vector<std::string>>(it->second.value)[0];
    }
    return defaultValue;
}

std::vector<std::string> ParameterList::getStringArray(
    const std::string& name, const std::vector<std::string>& defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::String, InterpolationType::None, -1, &it->second)) {
        return std::get<std::vector<std::string>>(it->second.value);
    }
    return defaultValue;
}

int ParameterList::getInt(const std::string& name, int defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Int, InterpolationType::None, 1, &it->second)) {
        return std::get<std::vector<int>>(it->second.value)[0];
    }
    return defaultValue;
}

std::vector<int> ParameterList::getIntArray(const std::string& name) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Int, InterpolationType::None, -1, &it->second)) {
        return std::get<std::vector<int>>(it->second.value);
    }
    return {};
}

bool ParameterList::getBoolean(const std::string& name, bool defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Bool, InterpolationType::None, 1, &it->second)) {
        return std::get<bool>(it->second.value);
    }
    return defaultValue;
}

float ParameterList::getFloat(const std::string& name, float defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Float, InterpolationType::None, 1, &it->second)) {
        return std::get<std::vector<float>>(it->second.value)[0];
    }
    return defaultValue;
}

image::Color ParameterList::getColor(const std::string& name, const image::Color& defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Color, InterpolationType::None, 1, &it->second)) {
        return std::get<image::Color>(it->second.value);
    }
    return defaultValue;
}

math::Point3 ParameterList::getPoint(const std::string& name, const math::Point3& defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Point, InterpolationType::None, 1, &it->second)) {
        const auto& floats = std::get<std::vector<float>>(it->second.value);
        return math::Point3(floats[0], floats[1], floats[2]);
    }
    return defaultValue;
}

math::Vector3 ParameterList::getVector(const std::string& name, const math::Vector3& defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Vector, InterpolationType::None, 1, &it->second)) {
        const auto& floats = std::get<std::vector<float>>(it->second.value);
        return math::Vector3(floats[0], floats[1], floats[2]);
    }
    return defaultValue;
}

math::Point2 ParameterList::getTexCoord(const std::string& name, const math::Point2& defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Texcoord, InterpolationType::None, 1, &it->second)) {
        const auto& floats = std::get<std::vector<float>>(it->second.value);
        return math::Point2(floats[0], floats[1]);
    }
    return defaultValue;
}

math::Matrix4 ParameterList::getMatrix(const std::string& name, const math::Matrix4& defaultValue) {
    auto it = parameters_.find(name);
    if (it != parameters_.end() &&
        isValidParameter(name, ParameterType::Matrix, InterpolationType::None, 1, &it->second)) {
        const auto& floats = std::get<std::vector<float>>(it->second.value);
        return math::Matrix4(floats.data(), true);
    }
    return defaultValue;
}

ParameterList::FloatParameter ParameterList::getFloatArray(const std::string& name) {
    auto it = parameters_.find(name);
    return getFloatParameter(name, ParameterType::Float,
                             it == parameters_.end() ? nullptr : &it->second);
}

ParameterList::FloatParameter ParameterList::getPointArray(const std::string& name) {
    auto it = parameters_.find(name);
    return getFloatParameter(name, ParameterType::Point,
                             it == parameters_.end() ? nullptr : &it->second);
}

ParameterList::FloatParameter ParameterList::getVectorArray(const std::string& name) {
    auto it = parameters_.find(name);
    return getFloatParameter(name, ParameterType::Vector,
                             it == parameters_.end() ? nullptr : &it->second);
}

ParameterList::FloatParameter ParameterList::getTexCoordArray(const std::string& name) {
    auto it = parameters_.find(name);
    return getFloatParameter(name, ParameterType::Texcoord,
                             it == parameters_.end() ? nullptr : &it->second);
}

ParameterList::FloatParameter ParameterList::getMatrixArray(const std::string& name) {
    auto it = parameters_.find(name);
    return getFloatParameter(name, ParameterType::Matrix,
                             it == parameters_.end() ? nullptr : &it->second);
}

bool ParameterList::hasParameter(const std::string& name) const {
    return parameters_.find(name) != parameters_.end();
}

void ParameterList::copyFrom(ParameterList& source) {
    for (auto& entry : source.parameters_) {
        entry.second.check();
        parameters_.insert_or_assign(entry.first, entry.second);
        parameters_.find(entry.first)->second.check();
    }
}

void ParameterList::markAllChecked() {
    for (auto& entry : parameters_) {
        entry.second.check();
    }
}

void ParameterList::add(const std::string& name, const Parameter& param) {
    if (name.empty()) {
        std::cerr << "Cannot declare parameter with empty name\n";
        return;
    }
    auto inserted = parameters_.insert_or_assign(name, param);
    if (!inserted.second) {
        std::cerr << "Parameter " << name << " was already defined -- overwriting\n";
    }
}

bool ParameterList::isValidParameter(const std::string& name, ParameterType type,
                                     InterpolationType interp, int requestedSize,
                                     Parameter* p) {
    if (p == nullptr) {
        return false;
    }
    if (p->type != type) {
        std::cerr << "Parameter " << name << " requested as a " << typeName(type)
                  << " - declared as " << typeName(p->type) << "\n";
        return false;
    }
    if (p->interp != interp) {
        std::cerr << "Parameter " << name << " requested as a " << interpName(interp)
                  << " - declared as " << interpName(p->interp) << "\n";
        return false;
    }
    if (requestedSize > 0 && p->size() != requestedSize) {
        std::cerr << "Parameter " << name << " requires " << requestedSize
                  << (requestedSize == 1 ? " value" : " values")
                  << " - declared with " << p->size() << "\n";
        return false;
    }
    p->check();
    return true;
}

ParameterList::FloatParameter ParameterList::getFloatParameter(const std::string& name,
                                                               ParameterType type,
                                                               Parameter* p) {
    if (p == nullptr) {
        return FloatParameter();
    }

    int requestedSize = -1;
    switch (p->interp) {
        case InterpolationType::None:
            requestedSize = -1;
            break;
        case InterpolationType::Vertex:
            requestedSize = numVerts_;
            break;
        case InterpolationType::Face:
            requestedSize = numFaces_;
            break;
        case InterpolationType::FaceVarying:
            requestedSize = numFaceVerts_;
            break;
    }

    if (!isValidParameter(name, type, p->interp, requestedSize, p)) {
        return FloatParameter();
    }
    return FloatParameter(p->interp, std::get<std::vector<float>>(p->value));
}

}}}  // namespace org::sunflow::core
