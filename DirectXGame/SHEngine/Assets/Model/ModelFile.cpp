#include "ModelFile.h"
#include "ModelLoader.h"
#include <Tool/AssetFile/AssetFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Logger/Logger.h>
#include <Utility/ConvertString.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <utility>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>

using namespace SHEngine;
namespace fs = std::filesystem;

namespace {

	// 保存する内容を変えたら上げる。古いファイルは読まず、原本から作り直す
	constexpr uint32_t kVersion = 1;

	// 1つのフォルダに複数ある場合は、先に書いた形式を優先する
	const std::vector<std::string> kModelExtensions = { ".fbx", ".obj", ".gltf", ".glb" };
	const std::vector<std::string> kImageExtensions = { ".png", ".jpg", ".jpeg", ".bmp", ".tga", ".dds" };

	std::string GetLowerExtension(const fs::path& path) {
		std::string extension = ConvertString(path.extension().wstring());
		std::transform(extension.begin(), extension.end(), extension.begin(),
			[](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
		return extension;
	}

	struct Original {
		std::string path;
		// .mtlや.binだけを変更した場合にも気づけるよう、フォルダ内で一番新しい日時にする(画像はTextureFileが見る)
		fs::file_time_type time = (fs::file_time_type::min)();
	};

	// @return フォルダにモデルファイルが無ければnullopt
	std::optional<Original> FindOriginal(const std::string& directory) {
		Original result;
		size_t best = kModelExtensions.size();
		std::error_code error;
		fs::directory_iterator it(fs::path(ConvertString(directory)), error);
		for (; !error && it != fs::directory_iterator(); it.increment(error)) {
			std::error_code fileError;
			if (!it->is_regular_file(fileError)) {
				continue;
			}
			const std::string extension = GetLowerExtension(it->path());
			if (std::find(kImageExtensions.begin(), kImageExtensions.end(), extension) != kImageExtensions.end()) {
				continue;
			}
			const fs::file_time_type time = it->last_write_time(fileError);
			if (!fileError) {
				result.time = (std::max)(result.time, time);
			}
			const size_t priority = std::find(kModelExtensions.begin(), kModelExtensions.end(), extension) - kModelExtensions.begin();
			if (priority < best) {
				best = priority;
				result.path = ConvertString(it->path().generic_wstring());
			}
		}
		return best < kModelExtensions.size() ? std::optional(result) : std::nullopt;
	}

	std::string GetEncodedPath(const std::string& directory) {
		return AssetFile::ToEncodedPath(directory + ".model");
	}

	// ================- 保存 -================

	// @brief 頂点データを登録する。モデルが持っていない(すべて0の)要素は、空にして容量を減らす
	template<typename T>
	void RegisterVertices(BinaryManager& file, const std::vector<T>& vertices) {
		const uint8_t* bytes = reinterpret_cast<const uint8_t*>(vertices.data());
		const bool isEmpty = std::all_of(bytes, bytes + vertices.size() * sizeof(T), [](uint8_t byte) { return byte == 0; });
		file.Register(isEmpty ? std::vector<T>{} : vertices);
	}

	template<typename T>
	bool ReverseVertices(BinaryManager& file, std::vector<T>& vertices, size_t vertexCount) {
		if (!file.Reverse(vertices)) {
			return false;
		}
		if (vertices.empty()) {
			vertices.resize(vertexCount, T{});
		}
		return vertices.size() == vertexCount;
	}

	void SaveModel(BinaryManager& file, const ModelData& model) {
		file.Register(static_cast<uint32_t>(model.nodes.size()));
		for (const Node& node : model.nodes) {
			file.Register(node.name);
			file.Register(node.localTransform);
			file.Register(node.localMatrix);
			file.Register(node.parent);
			file.Register(node.children);
			file.Register(node.meshIndex);
			file.Register(node.skinIndex);
		}

		file.Register(static_cast<uint32_t>(model.meshes.size()));
		for (const Mesh& mesh : model.meshes) {
			file.Register(mesh.name);
			file.Register(mesh.position);
			RegisterVertices(file, mesh.normal);
			RegisterVertices(file, mesh.texcoord);
			RegisterVertices(file, mesh.color);
			RegisterVertices(file, mesh.vertexInfluences);
			file.Register(mesh.indices);
			file.Register(mesh.primitives);
		}

		file.Register(static_cast<uint32_t>(model.materials.size()));
		for (const Material& material : model.materials) {
			file.Register(material.name);
			file.Register(material.baseColor);
			file.Register(material.metallic);
			file.Register(material.roughness);
			file.Register(material.texturePath);
			file.Register(material.normalTexturePath);
		}

		file.Register(model.skeleton.rootNode);
		file.Register(model.skeleton.rootMatrix);
		file.Register(static_cast<uint32_t>(model.skeleton.joints.size()));
		for (const Joint& joint : model.skeleton.joints) {
			file.Register(joint.name);
			file.Register(joint.nodeIndex);
			file.Register(joint.inverseBindMatrix);
		}
	}

	void SaveAnimations(BinaryManager& file, const std::unordered_map<std::string, Animation>& animations) {
		// 同じ内容なら同じファイルになるよう、名前順に並べる
		const std::map<std::string, Animation> sorted(animations.begin(), animations.end());
		file.Register(static_cast<uint32_t>(sorted.size()));
		for (const auto& [name, animation] : sorted) {
			file.Register(name);
			file.Register(animation.duration);
			const std::map<std::string, NodeAnimation> nodes(animation.nodeAnimations.begin(), animation.nodeAnimations.end());
			file.Register(static_cast<uint32_t>(nodes.size()));
			for (const auto& [nodeName, node] : nodes) {
				file.Register(nodeName);
				file.Register(node.position.keyframes);
				file.Register(node.rotate.keyframes);
				file.Register(node.scale.keyframes);
			}
		}
	}

	// ================- 読み込み -================
	// 失敗は BinaryManager が記録するので、最後に IsFailed でまとめて調べる。
	// 壊れたデータは AssetCodec がハッシュ値で弾いているため、要素数はそのまま信用してよい

	uint32_t ReverseCount(BinaryManager& file) {
		uint32_t count = 0;
		file.Reverse(count);
		return count;
	}

	bool LoadModelData(BinaryManager& file, ModelData& model) {
		model.nodes.resize(ReverseCount(file));
		for (Node& node : model.nodes) {
			file.Reverse(node.name);
			file.Reverse(node.localTransform);
			file.Reverse(node.localMatrix);
			file.Reverse(node.parent);
			file.Reverse(node.children);
			file.Reverse(node.meshIndex);
			file.Reverse(node.skinIndex);
		}

		model.meshes.resize(ReverseCount(file));
		for (Mesh& mesh : model.meshes) {
			file.Reverse(mesh.name);
			file.Reverse(mesh.position);
			const size_t vertexCount = mesh.position.size();
			if (!ReverseVertices(file, mesh.normal, vertexCount) ||
				!ReverseVertices(file, mesh.texcoord, vertexCount) ||
				!ReverseVertices(file, mesh.color, vertexCount) ||
				!ReverseVertices(file, mesh.vertexInfluences, vertexCount)) {
				return false;
			}
			file.Reverse(mesh.indices);
			file.Reverse(mesh.primitives);
		}

		model.materials.resize(ReverseCount(file));
		for (Material& material : model.materials) {
			file.Reverse(material.name);
			file.Reverse(material.baseColor);
			file.Reverse(material.metallic);
			file.Reverse(material.roughness);
			file.Reverse(material.texturePath);
			file.Reverse(material.normalTexturePath);
		}

		file.Reverse(model.skeleton.rootNode);
		file.Reverse(model.skeleton.rootMatrix);
		model.skeleton.joints.resize(ReverseCount(file));
		for (Joint& joint : model.skeleton.joints) {
			file.Reverse(joint.name);
			file.Reverse(joint.nodeIndex);
			file.Reverse(joint.inverseBindMatrix);
		}
		return !file.IsFailed();
	}

	bool LoadAnimations(BinaryManager& file, std::unordered_map<std::string, Animation>& animations) {
		const uint32_t count = ReverseCount(file);
		for (uint32_t i = 0; i < count && !file.IsFailed(); ++i) {
			std::string name;
			file.Reverse(name);
			Animation& animation = animations[name];
			file.Reverse(animation.duration);
			const uint32_t nodeCount = ReverseCount(file);
			for (uint32_t n = 0; n < nodeCount && !file.IsFailed(); ++n) {
				std::string nodeName;
				file.Reverse(nodeName);
				NodeAnimation& node = animation.nodeAnimations[nodeName];
				file.Reverse(node.position.keyframes);
				file.Reverse(node.rotate.keyframes);
				file.Reverse(node.scale.keyframes);
			}
		}
		return !file.IsFailed();
	}

	bool LoadConverted(const std::string& encodedPath, ModelFile::Data& out) {
		std::vector<uint8_t> bytes;
		if (!AssetFile::LoadEncoded(encodedPath, bytes)) {
			return false;
		}
		BinaryManager file;
		file.BootRawData(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
		uint32_t version = 0;
		ModelFile::Data loaded{};
		if (!file.Reverse(version) || version != kVersion ||
			!LoadModelData(file, loaded.model) || !LoadAnimations(file, loaded.animations) || !file.IsEnd()) {
			return false;
		}
		out = std::move(loaded);
		return true;
	}

	// ================- 変換 -================

	// @brief 原本をAssimpで読み、変換済みファイルを保存する
	bool Convert(const std::string& directory, const Original& original, ModelFile::Data& out) {
		Assimp::Importer importer;
		const aiScene* scene = importer.ReadFile(original.path.c_str(),
			aiProcess_MakeLeftHanded | aiProcess_FlipWindingOrder | aiProcess_FlipUVs | aiProcess_Triangulate);
		if (!scene) {
			GetLogger("Engine")->error("Failed to load model: {} - Error: {}", original.path, importer.GetErrorString());
			return false;
		}

		out = {};
		out.model.nodes = ModelLoader::LoadNodes(scene);
		out.model.meshes = ModelLoader::LoadMeshes(scene);
		out.model.materials = ModelLoader::LoadMaterials(scene);
		out.model.skeleton = ModelLoader::CreateSkeleton(out.model.nodes, scene);
		out.animations = ModelLoader::LoadAnimations(scene);

		BinaryManager file;
		file.Register(kVersion);
		SaveModel(file, out.model);
		SaveAnimations(file, out.animations);
		const std::string raw = file.GetOutputRawData();
		AssetFile::SaveEncoded(GetEncodedPath(directory), std::vector<uint8_t>(raw.begin(), raw.end()), original.time);
		return true;
	}

	// @brief 原本があるモデルのフォルダ一覧
	std::vector<std::string> SearchOriginalDirectories(const std::string& root) {
		std::vector<std::string> result;
		for (const std::string& path : AssetFile::Search(root, kModelExtensions)) {
			AssetFile::AddUnique(result, path.substr(0, path.find_last_of('/')));
		}
		return result;
	}

} // namespace

namespace SHEngine::ModelFile {

	bool Load(const std::string& directory, Data& out) {
		const std::string encodedPath = GetEncodedPath(directory);
		const std::optional<Original> original = FindOriginal(directory);

		const bool canUseConverted = !original || AssetFile::IsUpToDate(encodedPath, original->time);
		if (!(canUseConverted && LoadConverted(encodedPath, out)) &&
			!(original && Convert(directory, *original, out))) {
			return false;
		}
		out.model.modelName = directory;
		return true;
	}

	void UpdateAll() {
		for (const char* root : { "Assets/.EngineResource/Model", "Assets/Model" }) {
			for (const std::string& directory : SearchOriginalDirectories(root)) {
				const std::optional<Original> original = FindOriginal(directory);
				if (original && !AssetFile::IsUpToDate(GetEncodedPath(directory), original->time)) {
					Data data;
					Convert(directory, *original, data);
				}
			}
		}
	}

	std::vector<std::string> SearchNames() {
		const std::string originalRoot = "Assets/Model/";
		const std::string encodedRoot = "Compiled/Model/";
		const std::string encodedExtension = ".model.dat";

		std::vector<std::string> result;
		for (const std::string& directory : SearchOriginalDirectories("Assets/Model")) {
			// Assets/Model 直下に置かれたファイルは、フォルダ名が無いので対象外
			if (directory.size() > originalRoot.size()) {
				result.push_back(directory.substr(originalRoot.size()));
			}
		}
		for (const std::string& path : AssetFile::Search("Compiled/Model", { encodedExtension })) {
			AssetFile::AddUnique(result, path.substr(encodedRoot.size(), path.size() - encodedRoot.size() - encodedExtension.size()));
		}
		std::sort(result.begin(), result.end());
		return result;
	}

} // namespace SHEngine::ModelFile
