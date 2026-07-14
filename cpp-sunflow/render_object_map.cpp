#include "render_object_map.hpp"
#include "core/acceleration_structure_factory.hpp"
#include "core/display/file_display.hpp"
#include "core/intersection_state.hpp"
#include "core/image_sampler.hpp"
#include "core/instance_list.hpp"
#include "core/light_server.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "math/math_utils.hpp"
#include "math/point3.hpp"
#include "math/vector3.hpp"

#include <algorithm>
#include <iostream>

namespace org { namespace sunflow { namespace core {

ColorPtr Shader::getRadiance(ShadingState& state) {
    (void) state;
    return image::Color::black();
}

void Shader::scatterPhoton(ShadingState& state, ColorPtr power) {
    (void) state;
    (void) power;
}

bool Shader::storesPhotons() const {
    return false;
}

int LightSource::getNumSamples() const {
    return 0;
}

void LightSource::getSamples(ShadingState& state) {
    (void) state;
}

image::Color LightSource::getPower() const {
    return image::Color();
}

void LightSource::getPhoton(double randX1,
                            double randY1,
                            double randX2,
                            double randY2,
                            math::Point3& point,
                            math::Vector3& direction,
                            image::Color& power) const {
    (void) randX1;
    (void) randY1;
    (void) randX2;
    (void) randY2;
    point.set(0.0f, 0.0f, 0.0f);
    direction.set(0.0f, 0.0f, 1.0f);
    power.set(0.0f, 0.0f, 0.0f);
}

Geometry::Geometry(std::shared_ptr<PrimitiveList> primitives)
    : primitives_(std::move(primitives)), tesselatable_(), accel_() {}

Geometry::Geometry(std::shared_ptr<Tesselatable> tesselatable)
    : primitives_(), tesselatable_(std::move(tesselatable)), accel_() {}

bool Geometry::update(ParameterList& pl, SunflowAPI* api) {
    if (primitives_) {
        if (!primitives_->update(pl, api)) {
            accel_.reset();
            return false;
        }
        std::string accelName = pl.getString("accel", "auto");
        accel_ = AccelerationStructureFactory::create(
            accelName, primitives_->getNumPrimitives(), true);
        if (accel_) {
            accel_->build(*primitives_);
        }
        return true;
    }
    if (tesselatable_) {
        if (!tesselatable_->update(pl, api)) {
            accel_.reset();
            return false;
        }
        primitives_ = tesselatable_->tesselate();
        if (primitives_) {
            std::string accelName = pl.getString("accel", "auto");
            accel_ = AccelerationStructureFactory::create(
                accelName, primitives_->getNumPrimitives(), true);
            if (accel_) {
                accel_->build(*primitives_);
            }
        }
        return primitives_ != nullptr;
    }
    return true;
}

BoundingBoxPtr Geometry::getWorldBounds(const math::Matrix4* objectToWorld) {
    if (primitives_) {
        return primitives_->getWorldBounds(objectToWorld);
    }
    return tesselatable_ ? tesselatable_->getWorldBounds(objectToWorld) : BoundingBoxPtr();
}

int Geometry::getNumPrimitives() const {
    return primitives_ ? primitives_->getNumPrimitives() : 0;
}

void Geometry::intersect(Ray& ray, IntersectionState& state) {
    if (primitives_) {
        if (accel_) {
            accel_->intersect(ray, state);
            return;
        }
        int n = primitives_->getNumPrimitives();
        for (int i = 0; i < n; ++i) {
            primitives_->intersectPrimitive(ray, i, state);
        }
    }
}

void Geometry::prepareShadingState(ShadingState& state) {
    if (primitives_) {
        primitives_->prepareShadingState(state);
    }
}

std::shared_ptr<PrimitiveList> Geometry::getBakingPrimitives() {
    return primitives_ ? primitives_->getBakingPrimitives() : std::shared_ptr<PrimitiveList>();
}

std::shared_ptr<PrimitiveList> Geometry::getPrimitiveList() const {
    return primitives_;
}

std::shared_ptr<AccelerationStructure> Geometry::getAccelerationStructure() const {
    return accel_;
}

Instance::Instance()
    : geometry_(), shaders_(), modifiers_(),
      objectToWorld_(math::Matrix4::IDENTITY),
      worldToObject_(math::Matrix4::IDENTITY),
      hasTransform_(false),
      bounds_(std::make_shared<math::BoundingBox>()) {}

bool Instance::update(ParameterList& pl, SunflowAPI* api) {
    (void) pl;
    (void) api;
    return true;
}

void Instance::setGeometry(std::shared_ptr<Geometry> geometry) {
    geometry_ = std::move(geometry);
    updateBounds();
}

void Instance::setTransform(const math::Matrix4& objectToWorld) {
    objectToWorld_ = objectToWorld;
    auto inverse = objectToWorld.inverse();
    if (inverse) {
        worldToObject_ = *inverse;
        hasTransform_ = true;
    } else {
        worldToObject_ = math::Matrix4::IDENTITY;
        hasTransform_ = false;
    }
    updateBounds();
}

bool Instance::hasGeometry(const std::shared_ptr<Geometry>& geometry) const {
    return geometry_ == geometry;
}

void Instance::addShader(std::shared_ptr<Shader> shader) {
    shaders_.push_back(std::move(shader));
}

void Instance::addModifier(std::shared_ptr<Modifier> modifier) {
    modifiers_.push_back(std::move(modifier));
}

void Instance::removeShader(const std::shared_ptr<Shader>& shader) {
    shaders_.erase(std::remove(shaders_.begin(), shaders_.end(), shader), shaders_.end());
}

void Instance::removeModifier(const std::shared_ptr<Modifier>& modifier) {
    modifiers_.erase(std::remove(modifiers_.begin(), modifiers_.end(), modifier), modifiers_.end());
}

void Instance::updateBounds() {
    bounds_ = geometry_ ? geometry_->getWorldBounds(hasTransform_ ? &objectToWorld_ : nullptr)
                        : std::make_shared<math::BoundingBox>();
}

BoundingBoxPtr Instance::getBounds() const {
    return bounds_;
}

int Instance::getNumPrimitives() const {
    return geometry_ ? geometry_->getNumPrimitives() : 0;
}

void Instance::intersect(Ray& ray, IntersectionState& state) {
    state.current = this;
    if (geometry_) {
        if (hasTransform_) {
            RayPtr localRay = ray.transform(worldToObject_);
            geometry_->intersect(*localRay, state);
            if (state.hit()) {
                ray.setMax(localRay->getMax());
            }
        } else {
            geometry_->intersect(ray, state);
        }
    }
}

void Instance::prepareShadingState(ShadingState& state) {
    if (geometry_) {
        geometry_->prepareShadingState(state);
        if (state.getNormal() && state.getGeoNormal()) {
            state.correctShadingNormal();
        }
        if (state.getModifier()) {
            state.getModifier()->modify(state);
        }
    }
}

math::Point3 Instance::transformObjectToWorld(const math::Point3& p) const {
    if (!hasTransform_) {
        return p;
    }
    return *objectToWorld_.transformP(p);
}

math::Point3 Instance::transformWorldToObject(const math::Point3& p) const {
    if (!hasTransform_) {
        return p;
    }
    return *worldToObject_.transformP(p);
}

math::Vector3 Instance::transformVectorObjectToWorld(const math::Vector3& v) const {
    if (!hasTransform_) {
        return v;
    }
    return *objectToWorld_.transformV(v);
}

math::Vector3 Instance::transformVectorWorldToObject(const math::Vector3& v) const {
    if (!hasTransform_) {
        return v;
    }
    return *worldToObject_.transformV(v);
}

math::Vector3 Instance::transformNormalObjectToWorld(const math::Vector3& n) const {
    if (!hasTransform_) {
        return n;
    }
    return *worldToObject_.transformTransposeV(n);
}

math::Vector3 Instance::transformNormalWorldToObject(const math::Vector3& n) const {
    if (!hasTransform_) {
        return n;
    }
    return *objectToWorld_.transformTransposeV(n);
}

RayPtr Instance::transformWorldToObject(const Ray& ray) const {
    return hasTransform_ ? ray.transform(worldToObject_) : std::make_shared<Ray>(ray);
}

Shader* Instance::getShader(int i) const {
    if (i < 0 || static_cast<std::size_t>(i) >= shaders_.size()) {
        return nullptr;
    }
    return shaders_[static_cast<std::size_t>(i)].get();
}

Modifier* Instance::getModifier(int i) const {
    if (i < 0 || static_cast<std::size_t>(i) >= modifiers_.size()) {
        return nullptr;
    }
    return modifiers_[static_cast<std::size_t>(i)].get();
}

std::shared_ptr<PrimitiveList> Instance::getBakingPrimitives() const {
    return geometry_ ? geometry_->getBakingPrimitives() : std::shared_ptr<PrimitiveList>();
}

std::shared_ptr<Geometry> Instance::getGeometry() const {
    return geometry_;
}

std::size_t Instance::shaderCount() const {
    return shaders_.size();
}

std::size_t Instance::modifierCount() const {
    return modifiers_.size();
}

Scene::Scene()
    : instances_(), infinite_(), lights_(), instanceList_(), accel_(),
      lightServer_(std::make_shared<LightServer>()), camera_(), accelMode_("auto"),
      imageWidth_(640), imageHeight_(480), threads_(0), lowPriority_(true),
      rebuildAccel_(true) {}

int Scene::getThreads() const {
    return threads_ <= 0 ? 1 : threads_;
}

int Scene::getThreadPriority() const {
    return lowPriority_ ? 1 : 5;
}

void Scene::setCamera(std::shared_ptr<Camera> camera) {
    camera_ = std::move(camera);
}

std::shared_ptr<Camera> Scene::getCamera() const {
    return camera_;
}

void Scene::setAccelerationMode(std::string mode) {
    accelMode_ = std::move(mode);
    accel_.reset();
    rebuildAccel_ = true;
}

const std::string& Scene::accelerationMode() const {
    return accelMode_;
}

void Scene::setInstanceLists(std::vector<std::shared_ptr<Instance>> instances,
                             std::vector<std::shared_ptr<Instance>> infinite) {
    instances_ = std::move(instances);
    infinite_ = std::move(infinite);
    instanceList_.reset();
    accel_.reset();
    rebuildAccel_ = true;
}

void Scene::setLightList(std::vector<std::shared_ptr<LightSource>> lights) {
    lights_ = std::move(lights);
}

const std::vector<std::shared_ptr<LightSource>>& Scene::getLightList() const {
    return lights_;
}

const std::vector<std::shared_ptr<Instance>>& Scene::getFiniteInstances() const {
    return instances_;
}

const std::vector<std::shared_ptr<Instance>>& Scene::getInfiniteInstances() const {
    return infinite_;
}

void Scene::buildAcceleration() {
    instanceList_ = std::make_shared<InstanceList>(instances_);
    accel_ = AccelerationStructureFactory::create(accelMode_, instanceList_->getNumPrimitives(), false);
    if (accel_) {
        accel_->build(*instanceList_);
    }
    rebuildAccel_ = false;
}

void Scene::intersect(Ray& ray, IntersectionState& state) {
    state.instance = nullptr;
    state.current = nullptr;
    if (rebuildAccel_) {
        buildAcceleration();
    }
    for (const auto& instance : infinite_) {
        if (instance) {
            instance->intersect(ray, state);
        }
    }
    if (accel_) {
        accel_->intersect(ray, state);
    } else if (instanceList_) {
        int n = instanceList_->getNumPrimitives();
        for (int i = 0; i < n; ++i) {
            instanceList_->intersectPrimitive(ray, i, state);
        }
    }
}

ShadingStatePtr Scene::getRadiance(IntersectionState& istate,
                                   float rx,
                                   float ry,
                                   double lensU,
                                   double lensV,
                                   double time,
                                   int instance) {
    (void) instance;
    if (!camera_) {
        return {};
    }

    RayPtr ray = camera_->getRay(rx, ry, imageWidth_, imageHeight_, lensU, lensV, time);
    if (!ray) {
        return {};
    }
    return lightServer_ ? lightServer_->getRadiance(*this, ray, istate, rx, ry, instance)
                        : ShadingStatePtr();
}

void Scene::render(Options& options, ImageSampler* sampler, Display* display) {
    threads_ = options.getInt("threads", 0);
    lowPriority_ = options.getBoolean("threads.lowPriority", true);
    imageWidth_ = math::MathUtils::clamp(options.getInt("resolutionX", 640), 1, 1 << 14);
    imageHeight_ = math::MathUtils::clamp(options.getInt("resolutionY", 480), 1, 1 << 14);
    if (lightServer_) {
        lightServer_->update(options);
    }

    if (!camera_) {
        std::cerr << "No camera found\n";
        return;
    }

    if (rebuildAccel_) {
        buildAcceleration();
    }
    if (!sampler) {
        return;
    }

    std::unique_ptr<display::FileDisplay> defaultDisplay;
    if (!display) {
        defaultDisplay = std::make_unique<display::FileDisplay>(false);
        display = defaultDisplay.get();
    }

    if (sampler->prepare(options, *this, imageWidth_, imageHeight_)) {
        sampler->render(*display);
    }
}

std::size_t Scene::finiteInstanceCount() const {
    return instances_.size();
}

std::size_t Scene::infiniteInstanceCount() const {
    return infinite_.size();
}

std::size_t Scene::lightCount() const {
    return lights_.size();
}

int Scene::imageWidth() const {
    return imageWidth_;
}

int Scene::imageHeight() const {
    return imageHeight_;
}

bool Scene::accelerationNeedsRebuild() const {
    return rebuildAccel_;
}

std::shared_ptr<AccelerationStructure> Scene::getAccelerationStructure() const {
    return accel_;
}

}}}  // namespace org::sunflow::core

namespace org { namespace sunflow {

RenderObjectMap::RenderObjectHandle::RenderObjectHandle()
    : object(), type(RenderObjectType::Unknown) {}

RenderObjectMap::RenderObjectHandle::RenderObjectHandle(
    std::shared_ptr<core::RenderObject> object_, RenderObjectType type_)
    : object(std::move(object_)), type(type_) {}

bool RenderObjectMap::RenderObjectHandle::update(core::ParameterList& pl, core::SunflowAPI* api) {
    return object && object->update(pl, api);
}

const char* RenderObjectMap::RenderObjectHandle::typeName() const {
    switch (type) {
        case RenderObjectType::Unknown:  return "unknown";
        case RenderObjectType::Shader:   return "shader";
        case RenderObjectType::Modifier: return "modifier";
        case RenderObjectType::Geometry: return "geometry";
        case RenderObjectType::Instance: return "instance";
        case RenderObjectType::Light:    return "light";
        case RenderObjectType::Camera:   return "camera";
        case RenderObjectType::Options:  return "options";
    }
    return "unknown";
}

RenderObjectMap::RenderObjectMap()
    : renderObjects_(), rebuildInstanceList_(false), rebuildLightList_(false) {}

bool RenderObjectMap::has(const std::string& name) const {
    return renderObjects_.find(name) != renderObjects_.end();
}

void RenderObjectMap::remove(const std::string& name) {
    auto it = renderObjects_.find(name);
    if (it == renderObjects_.end()) {
        std::cerr << "Unable to remove \"" << name << "\" - object was not defined yet\n";
        return;
    }

    RenderObjectHandle handle = it->second;
    renderObjects_.erase(it);

    switch (handle.type) {
        case RenderObjectType::Shader: {
            auto shader = std::static_pointer_cast<core::Shader>(handle.object);
            for (auto& entry : renderObjects_) {
                auto instance = lookupInstance(entry.first);
                if (instance) {
                    instance->removeShader(shader);
                }
            }
            break;
        }
        case RenderObjectType::Modifier: {
            auto modifier = std::static_pointer_cast<core::Modifier>(handle.object);
            for (auto& entry : renderObjects_) {
                auto instance = lookupInstance(entry.first);
                if (instance) {
                    instance->removeModifier(modifier);
                }
            }
            break;
        }
        case RenderObjectType::Geometry: {
            auto geometry = std::static_pointer_cast<core::Geometry>(handle.object);
            std::vector<std::string> toRemove;
            for (const auto& entry : renderObjects_) {
                auto instance = lookupInstance(entry.first);
                if (instance && instance->hasGeometry(geometry)) {
                    toRemove.push_back(entry.first);
                }
            }
            for (const auto& instanceName : toRemove) {
                remove(instanceName);
            }
            break;
        }
        case RenderObjectType::Instance:
            rebuildInstanceList_ = true;
            break;
        case RenderObjectType::Light:
            rebuildLightList_ = true;
            break;
        default:
            break;
    }
}

bool RenderObjectMap::update(const std::string& name, core::ParameterList& pl, core::SunflowAPI* api) {
    auto it = renderObjects_.find(name);
    if (it == renderObjects_.end()) {
        std::cerr << "Unable to update \"" << name << "\" - object was not defined yet\n";
        return false;
    }

    bool success = it->second.update(pl, api);
    if (!success) {
        std::cerr << "Unable to update \"" << name << "\" - removing\n";
        remove(name);
        return false;
    }

    switch (it->second.type) {
        case RenderObjectType::Geometry:
        case RenderObjectType::Instance:
            rebuildInstanceList_ = true;
            break;
        case RenderObjectType::Light:
            rebuildLightList_ = true;
            break;
        default:
            break;
    }
    return true;
}

void RenderObjectMap::updateScene(core::Scene& scene) {
    if (rebuildInstanceList_) {
        std::vector<std::shared_ptr<core::Instance>> finite;
        std::vector<std::shared_ptr<core::Instance>> infinite;
        for (const auto& entry : renderObjects_) {
            auto instance = lookupInstance(entry.first);
            if (instance) {
                instance->updateBounds();
                if (instance->getBounds()) {
                    finite.push_back(instance);
                } else {
                    infinite.push_back(instance);
                }
            }
        }
        scene.setInstanceLists(std::move(finite), std::move(infinite));
        rebuildInstanceList_ = false;
    }

    if (rebuildLightList_) {
        std::vector<std::shared_ptr<core::LightSource>> lights;
        for (const auto& entry : renderObjects_) {
            auto light = lookupLight(entry.first);
            if (light) {
                lights.push_back(light);
            }
        }
        scene.setLightList(std::move(lights));
        rebuildLightList_ = false;
    }
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::Shader> shader) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(std::move(shader), RenderObjectType::Shader));
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::Modifier> modifier) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(std::move(modifier), RenderObjectType::Modifier));
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::PrimitiveList> primitives) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(
        std::make_shared<core::Geometry>(std::move(primitives)), RenderObjectType::Geometry));
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::Tesselatable> tesselatable) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(
        std::make_shared<core::Geometry>(std::move(tesselatable)), RenderObjectType::Geometry));
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::Instance> instance) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(std::move(instance), RenderObjectType::Instance));
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::LightSource> light) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(std::move(light), RenderObjectType::Light));
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::Camera> camera) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(std::move(camera), RenderObjectType::Camera));
}

void RenderObjectMap::put(const std::string& name, std::shared_ptr<core::Options> options) {
    renderObjects_.insert_or_assign(name, RenderObjectHandle(std::move(options), RenderObjectType::Options));
}

std::shared_ptr<core::Geometry> RenderObjectMap::lookupGeometry(const std::string& name) const {
    return lookupAs<core::Geometry>(name, RenderObjectType::Geometry);
}

std::shared_ptr<core::Instance> RenderObjectMap::lookupInstance(const std::string& name) const {
    return lookupAs<core::Instance>(name, RenderObjectType::Instance);
}

std::shared_ptr<core::Camera> RenderObjectMap::lookupCamera(const std::string& name) const {
    return lookupAs<core::Camera>(name, RenderObjectType::Camera);
}

std::shared_ptr<core::Options> RenderObjectMap::lookupOptions(const std::string& name) const {
    return lookupAs<core::Options>(name, RenderObjectType::Options);
}

std::shared_ptr<core::Shader> RenderObjectMap::lookupShader(const std::string& name) const {
    return lookupAs<core::Shader>(name, RenderObjectType::Shader);
}

std::shared_ptr<core::Modifier> RenderObjectMap::lookupModifier(const std::string& name) const {
    return lookupAs<core::Modifier>(name, RenderObjectType::Modifier);
}

std::shared_ptr<core::LightSource> RenderObjectMap::lookupLight(const std::string& name) const {
    return lookupAs<core::LightSource>(name, RenderObjectType::Light);
}

bool RenderObjectMap::needsInstanceListRebuild() const {
    return rebuildInstanceList_;
}

bool RenderObjectMap::needsLightListRebuild() const {
    return rebuildLightList_;
}

template <typename T>
std::shared_ptr<T> RenderObjectMap::lookupAs(const std::string& name, RenderObjectType type) const {
    auto it = renderObjects_.find(name);
    if (it == renderObjects_.end() || it->second.type != type) {
        return {};
    }
    return std::static_pointer_cast<T>(it->second.object);
}

}}  // namespace org::sunflow
