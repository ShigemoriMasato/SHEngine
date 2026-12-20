#include "SurfaceModel.h"
#include "EmitFuncUtility.h"
#include <Assets/Texture/TextureData.h>
#include <algorithm>
#include <random>
#include <vector>

namespace {

	// SurfaceModel.CS.hlsl の kNoTexture と合わせる
	constexpr uint32_t kNoTexture = 0xffffffff;

	// SurfaceModel.CS.hlsl の Triangle と同じレイアウト
	struct SurfaceTriangle {
		Vector3 position[3];
		Vector3 normal[3];
		Vector2 uv[3];
		Vector4 color;			// マテリアルの色
		uint32_t textureIndex;	// マテリアルのテクスチャ
	};
	static_assert(sizeof(SurfaceTriangle) == 116, "SurfaceModel.CS.hlsl の Triangle と合わせる");

	Vector3 Cross(const Vector3& a, const Vector3& b) {
		return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
	}

	Vector3 Subtract(const Vector3& a, const Vector3& b) {
		return { a.x - b.x, a.y - b.y, a.z - b.z };
	}

	/// @brief モデルの全三角形と、選ばれやすさに使う面積を集める
	void CollectTriangles(const ModelData& model, std::vector<SurfaceTriangle>& triangles, std::vector<double>& areas) {
		for (const Mesh& mesh : model.meshes) {
			const size_t vertexCount = mesh.position.size();
			for (const Primitive& primitive : mesh.primitives) {
				Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
				uint32_t textureIndex = kNoTexture;
				if (primitive.materialIndex < model.materials.size()) {
					const Material& material = model.materials[primitive.materialIndex];
					color = material.baseColor;
					if (material.textureIndex >= 0) {
						textureIndex = uint32_t(material.textureIndex);
					}
				}

				const size_t end = (std::min)(size_t(primitive.indexOffset) + primitive.indexCount, mesh.indices.size());
				for (size_t i = primitive.indexOffset; i + 2 < end; i += 3) {
					const uint32_t index[3] = { mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2] };
					if (index[0] >= vertexCount || index[1] >= vertexCount || index[2] >= vertexCount) {
						continue;
					}

					SurfaceTriangle triangle{};
					for (int v = 0; v < 3; ++v) {
						triangle.position[v] = mesh.position[index[v]];
					}
					const Vector3 faceNormal = Cross(
						Subtract(triangle.position[1], triangle.position[0]),
						Subtract(triangle.position[2], triangle.position[0]));
					const float doubleArea = faceNormal.Length();
					if (!(doubleArea > 0.0f)) {
						continue;
					}

					for (int v = 0; v < 3; ++v) {
						const bool hasNormal = index[v] < mesh.normal.size() && mesh.normal[index[v]].Length() > 0.0f;
						triangle.normal[v] = hasNormal ? mesh.normal[index[v]] : faceNormal.Normalize();
						if (index[v] < mesh.texcoord.size()) {
							triangle.uv[v] = mesh.texcoord[index[v]];
						}
					}
					triangle.color = color;
					triangle.textureIndex = textureIndex;

					triangles.push_back(triangle);
					areas.push_back(0.5 * double(doubleArea));
				}
			}
		}
	}

}

bool Particle::SurfaceModel::SetupSurfaceModel(SHEngine::ComputeTrigger* trigger, SHEngine::BufferContainer* container,
	const ModelData* modelData, const Desc& desc) {
	if (!trigger || !container || !modelData) {
		return false;
	}

	std::vector<SurfaceTriangle> triangles;
	std::vector<double> areas;
	CollectTriangles(*modelData, triangles, areas);
	if (triangles.empty()) {
		return false;
	}

	// 面積に比例して三角形を選ぶ (大きい三角形にも小さい三角形にも同じ密度で置くため)
	std::vector<float> aliasProbability;
	std::vector<uint32_t> aliasIndex;
	Particle::EmitFunc::BuildAliasTable(areas, aliasProbability, aliasIndex);

	// シェーダーの Config と同じレイアウト
	struct SurfaceConfig {
		uint32_t triangleCount;
		uint32_t seed;
		uint32_t maxAttempts;
		uint32_t textureIndex;	// kNoTexture ならマテリアルのテクスチャ

		Vector4 color;

		float scale;
		float densityContrast;
		float padding[2];
	};
	static_assert(sizeof(SurfaceConfig) == 48, "SurfaceModel.CS.hlsl の Config と合わせる");
	static std::random_device seedDevice;

	const uint32_t triangleCount = uint32_t(triangles.size());
	SurfaceConfig config{};
	config.triangleCount = triangleCount;
	config.seed = desc.seed != 0 ? desc.seed : seedDevice();
	config.maxAttempts = (std::max)(desc.maxAttempts, 1u);
	config.textureIndex = kNoTexture;
	if (desc.texture && desc.texture->GetHandle() >= 0) {
		config.textureIndex = uint32_t(desc.texture->GetHandle());
	}
	config.color = desc.color;
	config.scale = (std::max)(desc.particleScale, 0.0f);
	config.densityContrast = (std::max)(desc.densityContrast, 0.0f);

	using Particle::EmitFunc::ReuseOrCreate;
	auto* configBuffer = ReuseOrCreate(trigger, container, BufferType::CBV, sizeof(SurfaceConfig), 1, "SurfaceConfig", "SurfaceConfig");
	auto* triangleBuffer = ReuseOrCreate(trigger, container, BufferType::SRV, sizeof(SurfaceTriangle), triangleCount, "SurfaceTriangles", "SurfaceTriangle");
	auto* probabilityBuffer = ReuseOrCreate(trigger, container, BufferType::SRV, sizeof(float), triangleCount, "AliasProbability", "Probability");
	auto* aliasBuffer = ReuseOrCreate(trigger, container, BufferType::SRV, sizeof(uint32_t), triangleCount, "AliasIndex", "Alias");

	configBuffer->CopyBuffer(&config, sizeof(config));
	triangleBuffer->CopyBuffer(triangles.data(), sizeof(SurfaceTriangle) * triangles.size());
	probabilityBuffer->CopyBuffer(aliasProbability.data(), sizeof(float) * aliasProbability.size());
	aliasBuffer->CopyBuffer(aliasIndex.data(), sizeof(uint32_t) * aliasIndex.size());

	// b0: パーティクル数, t0: indexList, u0~u3: position/rotation/scale/color は trigger に既定として割り当て済みのものを使う
	trigger->Bind("SurfaceConfig", configBuffer);
	trigger->Bind("SurfaceTriangles", triangleBuffer);
	trigger->Bind("AliasProbability", probabilityBuffer);
	trigger->Bind("AliasIndex", aliasBuffer);

	// 保存データ(ComputeGraphウィンドウで編集・保存したもの)がなければ既定のグラフを作る
	if (SHEngine::ComputeGraph* graph = trigger->GetGraph(); graph->HasNoDispatch()) {
		using SHEngine::SlotRequest;
		auto id = graph->AppendDispatch("Particle/EmitFunc/SurfaceModel.CS.hlsl", "Particles");
		graph->ConnectArgument(id, SlotRequest::Type::CBV, 1, "SurfaceConfig");
		graph->ConnectArgument(id, SlotRequest::Type::SRV, 1, "SurfaceTriangles");
		graph->ConnectArgument(id, SlotRequest::Type::SRV, 2, "AliasProbability");
		graph->ConnectArgument(id, SlotRequest::Type::SRV, 3, "AliasIndex");
	}

	// 実行は呼び出し側に任せる(Emitter::Request / ComputeTrigger::Fire)
	return true;
}
