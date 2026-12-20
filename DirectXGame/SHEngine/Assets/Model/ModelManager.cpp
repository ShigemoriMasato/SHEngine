#include "ModelManager.h"

#include "ModelFile.h"
#include "ModelLoader.h"

#include <cassert>

using namespace SHEngine;

namespace {
	const std::string kOriginalRoot = "Assets/";

	// @brief 書式を統一する。Assets/から始まっていなければ、Assets/Model/以下とみなす
	std::string NormalizePath(const std::string& filePath) {
		return filePath.starts_with(kOriginalRoot) ? filePath : "Assets/Model/" + filePath;
	}
}

void ModelManager::Initialize(TextureManager* textureManager) {
	modelFilePaths_.clear();
	modelData_.clear();
	textureManager_ = textureManager;

	logger_ = GetLogger("Engine");

	// 原本を変更していれば、変換済みファイルを作り直す
	ModelFile::UpdateAll();

	LoadModel("Assets/.EngineResource/Model/Cube");
	LoadModel("Assets/.EngineResource/Model/Plane");
	LoadModel("Assets/.EngineResource/Model/Sphere");
	LoadModel("Assets/.EngineResource/Model/SimpleSkin");
	LoadModel("Assets/.EngineResource/Model/DefaultDesc");
	LoadModel("Assets/.EngineResource/Model/Camera");
	LoadModel("Assets/.EngineResource/Model/Octa");
}

const ModelData* ModelManager::LoadModel(const std::string& filePath) {
	// 書式統一後のファイルパス
	const std::string path = NormalizePath(filePath);

	// すでに読み込んでいたらそれを返す
	const auto it = modelFilePaths_.find(path);
	if (it != modelFilePaths_.end()) {
		logger_->debug("Model already loaded: {}", path);
		return modelData_[it->second].get();
	}

	logger_->info("Loading Model: {}", path);

	ModelFile::Data file;
	if (!ModelFile::Load(path, file)) {
		logger_->error("Model not found or broken: {}", path);
		return nullptr;
	}
	ModelLoader::ResolveTextures(file.model.materials, path.substr(kOriginalRoot.length()), textureManager_);

	int id = int(modelData_.size());
	auto& modelData = modelData_.emplace_back(std::make_unique<ModelData>(std::move(file.model)));
	modelFilePaths_[path] = id;
	// LoadAnimationで読み直さずに済むよう、取っておく
	animations_[path] = std::move(file.animations);

	return modelData.get();
}

const ModelData* SHEngine::ModelManager::GetModelData(TestModel model) {
	return modelData_[static_cast<int>(model)].get();
}

const ModelData* SHEngine::ModelManager::GetModelData(const std::string& filePath) {
	return LoadModel(filePath);
}

void ModelManager::LoadAllModels() {
	for (const auto& filePath : ModelFile::SearchNames()) {
		LoadModel(filePath);
	}
}

std::vector<std::string> ModelManager::SearchModelNames() {
	return ModelFile::SearchNames();
}

bool ModelManager::IsLoaded(const std::string& name) const {
	return modelFilePaths_.contains(NormalizePath(name));
}

Animation ModelManager::LoadAnimation(std::string filePath, std::string animationName) {
	filePath = NormalizePath(filePath);

	auto file = animations_.find(filePath);
	if (file == animations_.end()) {
		ModelFile::Data data;
		if (!ModelFile::Load(filePath, data)) {
			logger_->error("Model not found or broken: {}", filePath);
			assert(false && "ModelManager::LoadAnimation: Failed to load model");
			return Animation{};
		}
		file = animations_.emplace(filePath, std::move(data.animations)).first;
	}

	const auto& animations = file->second;
	if (animations.empty()) {
		logger_->error("No animations found in file: {}", filePath);
		assert(false && "ModelManager::LoadAnimation: No animations found");
		return Animation{};
	}

	if (animationName.empty()) {
		return animations.begin()->second;
	}

	auto it = animations.find(animationName);
	if (it == animations.end()) {
		logger_->error("Animation not found: {} in file: {}", animationName, filePath);
		assert(false && "ModelManager::LoadAnimation: Animation not found");
		return Animation{};
	}
	return it->second;
}
