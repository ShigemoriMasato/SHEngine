#pragma once
#include "ModelData.h"
#include <assimp/scene.h>
#include <unordered_set>
#include <Assets/Texture/TextureManager.h>

namespace ModelLoader {
	/// @brief aiNodeを再帰的にたどり、nodes に親子関係ごと追加する
	void CreateNodes(const aiNode* node, std::vector<Node>& nodes, uint32_t parentIndex);

	// 以下、assimpのシーンからモデルの各データを取り出す
	std::vector<Node> LoadNodes(const aiScene* scene);
	std::vector<Mesh> LoadMeshes(const aiScene* scene);
	std::vector<Vector3> LoadPositions(const aiMesh* ai_mesh);
	std::vector<Vector3> LoadNormals(const aiMesh* ai_mesh);
	std::vector<Vector2> LoadTexcoords(const aiMesh* ai_mesh);
	std::vector<Vector4> LoadColors(const aiMesh* ai_mesh);
	std::vector<VertexInfluence> LoadVertexInfluences(const aiMesh* ai_mesh);
	std::vector<uint32_t> LoadIndices(const aiMesh* ai_mesh);
	std::vector<Primitive> LoadPrimitives(const aiMesh* ai_mesh);

	/// @brief マテリアルを取り出す。テクスチャはパスだけで、読み込みは ResolveTextures で行う
	std::vector<Material> LoadMaterials(const aiScene* scene);
	/// @brief マテリアルのテクスチャを読み込み、番号を設定する
	/// @param directoryPath モデルのフォルダ(Assets/以下のパス)
	void ResolveTextures(std::vector<Material>& materials, const std::string& directoryPath, SHEngine::TextureManager* textureManager);
	std::vector<uint32_t> LoadMaterialIndices(const aiMesh* ai_mesh);

	/// @brief ボーンを持つノードからSkeletonを作り、逆バインド行列を設定する
	Skeleton CreateSkeleton(std::vector<Node>& nodes, const aiScene* scene);

	/// @brief 頂点が指すボーンの番号を、メッシュごとの番号から Skeleton::joints の番号に付け替える
	void RemapVertexInfluences(std::vector<Mesh>& meshes, const Skeleton& skeleton, const aiScene* scene);

	/// @brief ノード木をたどり、boneNames に含まれるノードをJointとして追加する
	/// @return 追加したJointのインデックス
	int32_t CreateJoint(std::vector<Node>& nodes, int current, const std::optional<int32_t>& parent, Skeleton& skeleton, std::unordered_set<std::string>& boneNames, Matrix4x4 parentAccumulated);

	/// @brief シーン内のアニメーションを名前ごとに読み込む
	std::unordered_map<std::string, Animation>  LoadAnimations(const aiScene* scene);
}
