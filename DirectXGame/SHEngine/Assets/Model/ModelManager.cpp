#include "ModelManager.h"

#include <Utility/SearchFile.h>
#include <Utility/Easing.h>
#include <Utility/MatrixFactory.h>
#include "ModelLoader.h"

#include <algorithm>
#include <cassert>
#include <cctype>
#include <filesystem>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>

using namespace SHEngine;

namespace {
	std::string ExtensionSearcher(std::string directoryPath, std::vector<std::string> ext) {
		if (ext.empty()) {
			return "";
		}

		auto files = SearchFiles(directoryPath, ext.front());
		if (files.size() >= 1) {
			return files.front();
		}

		ext.erase(ext.begin());
		return ExtensionSearcher(directoryPath, ext);
	}
}

void ModelManager::Initialize(TextureManager* textureManager) {
	modelFilePaths_.clear();
	modelData_.clear();
	textureManager_ = textureManager;

	logger_ = GetLogger("Engine");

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
	std::string fileBuffer = filePath;
	// ファイルパスの確認と修正
	const std::string fileName = FilePathChecker(fileBuffer);

	// ファイル名が見つからない場合
	if (fileName.empty()) {
		logger_->error("Model file not found in directory: {}", fileBuffer);
		return 0; // キューブのIDを返す
	}

	// すでに読み込んでいたらIDを返す
	const auto it = modelFilePaths_.find(fileBuffer);
	if (it != modelFilePaths_.end()) {
		logger_->debug("Model already loaded: {}", fileBuffer);
		return modelData_[it->second].get();
	}

	logger_->info("Loading Model: {}/{}", fileBuffer, fileName);

	//Assimp
	Assimp::Importer importer;
	std::string path = (fileBuffer + "/" + fileName);
	const aiScene* scene = nullptr;
	scene = importer.ReadFile(path.c_str(), aiProcess_MakeLeftHanded | aiProcess_FlipWindingOrder | aiProcess_FlipUVs | aiProcess_Triangulate);
	if (!scene) {
		logger_->error("Failed to load model: {} - Error: {}", path, importer.GetErrorString());
		return 0; // キューブのIDを返す
	}

	//読み込み
	int id = int(modelData_.size());
	auto& modelData = modelData_.emplace_back(std::make_unique<ModelData>());
	*modelData = CreateModelData(scene, fileBuffer);
	modelFilePaths_[fileBuffer] = id;

	return modelData.get();
}

const ModelData* SHEngine::ModelManager::GetModelData(TestModel model) {
	return modelData_[static_cast<int>(model)].get();
}

const ModelData* SHEngine::ModelManager::GetModelData(const std::string& filePath) {
	return LoadModel(filePath);
}

void ModelManager::LoadAllModels() {
	auto files = SearchDirectoryNames("Assets/Model/");

	for (const auto& filePath : files) {
		LoadModel(filePath);
	}
}

std::vector<std::string> ModelManager::SearchModelNames() {
	namespace fs = std::filesystem;
	static const std::string kRoot = "Assets/Model/";
	static const std::vector<std::string> kExtensions = { ".fbx", ".obj", ".gltf", ".glb" };

	std::vector<std::string> result;
	std::error_code ec;
	if (!fs::is_directory(kRoot, ec)) {
		return result;
	}
	for (auto it = fs::recursive_directory_iterator(kRoot, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
		if (ec) {
			break;
		}
		if (!it->is_regular_file(ec)) {
			continue;
		}
		try {
			std::string extension = it->path().extension().string();
			std::transform(extension.begin(), extension.end(), extension.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (std::find(kExtensions.begin(), kExtensions.end(), extension) == kExtensions.end()) {
				continue;
			}
			// モデルファイルを含むフォルダ名(Assets/Model/ からの相対)がモデル名
			std::string name = fs::relative(it->path().parent_path(), kRoot, ec).generic_string();
			if (ec || name.empty() || name == ".") {
				continue;
			}
			if (std::find(result.begin(), result.end(), name) == result.end()) {
				result.push_back(name);
			}
		} catch (const std::exception&) {
			// 現在のコードページで表せないパスは無視する
		}
	}
	std::sort(result.begin(), result.end());
	return result;
}

bool ModelManager::IsLoaded(const std::string& name) const {
	const std::string path = name.starts_with("Assets/") ? name : "Assets/Model/" + name;
	return modelFilePaths_.contains(path);
}

Animation ModelManager::LoadAnimation(std::string filePath, std::string animationName) {

	std::string fileName = FilePathChecker(filePath);

	{
		auto it = animations_.find(filePath);
		if (it != animations_.end()) {
			logger_->debug("Animation already loaded: {}", filePath);

			if (it->second.empty()) {
				logger_->error("No animations found in file: {}", filePath);
				assert(false && "ModelManager::LoadAnimation: No animations found");
				return Animation{};
			}

			if (animationName.empty()) {
				return it->second.begin()->second;
			}

			auto it2 = it->second.find(animationName);
			if (it2 == it->second.end()) {
				logger_->error("Animation not found: {} in file: {}", animationName, filePath);
				assert(false && "ModelManager::LoadAnimation: Animation not found");
				return Animation{};
			}
			return it2->second;
		}
	}

	//Assimp
	Assimp::Importer importer;
	std::string path = (filePath + "/" + fileName);
	const aiScene* scene = nullptr;
	scene = importer.ReadFile(path.c_str(), aiProcess_MakeLeftHanded | aiProcess_FlipWindingOrder | aiProcess_FlipUVs | aiProcess_Triangulate);
	assert(scene && "ModelManager::LoadModel: Failed to load model");

	//読み込み
	auto animations = ModelLoader::LoadAnimations(scene);

	if (animations.empty()) {
		logger_->error("No animations found in file: {}", filePath);
		assert(false && "ModelManager::LoadAnimation: No animations found");
		return Animation{};
	}

	animations_[filePath] = animations;

	if (animationName.empty()) {
		return animations.begin()->second;
	}

	auto it = animations_[filePath].find(animationName);
	if (it == animations_[filePath].end()) {
		logger_->error("Animation not found: {} in file: {}", animationName, filePath);
		assert(false && "ModelManager::LoadAnimation: Animation not found");
		return Animation{};
	}

	return it->second;
}

std::string ModelManager::FilePathChecker(std::string& filePath) {
	//Assets/から始まっているか確認(Assets/Modelの可能性もあるのでAssets/のみ確認)
	std::string formatFirst = "Assets/";
	std::string factFilePath = "";
	if (filePath.length() < formatFirst.length()) {
		factFilePath = "Assets/Model/" + filePath;
	} else {
		for (int i = 0; i < formatFirst.length(); ++i) {
			if (filePath[i] != formatFirst[i]) {
				factFilePath = "Assets/Model/" + filePath;
				break;
			}

			if (i == formatFirst.length() - 1) {
				factFilePath = filePath;
			}
		}
	}
	filePath = factFilePath;

	std::vector<std::string> extensions = { ".fbx", ".obj", ".gltf", ".glb" };
	std::string fileName = ExtensionSearcher(filePath, extensions);

	return fileName;
}

ModelData SHEngine::ModelManager::CreateModelData(const aiScene* scene, std::string filePath) {
	ModelData result;
	const std::string ignoreString = "Assets/";
	std::string directoryPath = filePath.substr(ignoreString.length());

	//コードがごちゃつくのでModelLoaderに処理を投げる
	result.nodes = ModelLoader::LoadNodes(scene);
	result.meshes = ModelLoader::LoadMeshes(scene);

	result.materials = ModelLoader::LoadMaterials(scene, directoryPath, textureManager_);
	result.skeleton = ModelLoader::CreateSkeleton(result.nodes, scene);
	ModelLoader::RemapVertexInfluences(result.meshes, result.skeleton, scene);

	result.modelName = filePath;

	return result;
}
