#pragma once
#include <Utility/MyMath.h>
#include <Utility/DataStructures.h>
#include <algorithm>
#include <string>
#include <unordered_map>

/// @brief モデルの階層構造の1ノード
struct Node {
    std::string name;

    QuaternionTransform localTransform;
	Matrix4x4 localMatrix;

    int parent = -1;
    std::vector<uint32_t> children;

    int meshIndex = -1;
    int skinIndex = -1;
};

static constexpr int MAX_JOINTS_PER_VERTEX = 4;
/// @brief 頂点ごとに影響を受けるJointとウェイト
struct VertexInfluence {
    uint32_t joint[MAX_JOINTS_PER_VERTEX];
    float weight[MAX_JOINTS_PER_VERTEX];
};


/// @brief 同じマテリアルで描くインデックスの範囲
struct Primitive {
    uint32_t indexOffset;
    uint32_t indexCount = 3;
    uint32_t materialIndex;
};

/// @brief メッシュ1つ分の頂点・インデックス情報
struct Mesh {
    std::string name;

    std::vector<Vector3> position;
    std::vector<Vector3> normal;
	std::vector<Vector2> texcoord;
    std::vector<Vector4> color;
	std::vector<VertexInfluence> vertexInfluences;

    std::vector<uint32_t> indices;

    std::vector<Primitive> primitives;
};

/// @brief マテリアル情報
struct Material {
    std::string name;

    Vector4 baseColor = { 1,1,1,1 };

    float metallic = 1.0f;
    float roughness = 1.0f;

    int textureIndex = -1;
    int normalTexture = -1;

    // モデルファイルに書かれているテクスチャのパス。指定が無ければ空
    std::string texturePath;
    std::string normalTexturePath;
};

/// @brief スキニング用の関節。対応するノードと逆バインド行列を持つ
struct Joint {
    std::string name;
    uint32_t nodeIndex;
    Matrix4x4 inverseBindMatrix;
};

/// @brief Jointの一覧とルート
struct Skeleton {
    uint32_t rootNode;
	Matrix4x4 rootMatrix;
    std::vector<Joint> joints;
};

/// @brief 読み込んだモデル1つ分のデータ
struct ModelData {
    std::vector<Node> nodes;
    std::vector<Mesh> meshes;
    std::vector<Material> materials;
    Skeleton skeleton;
    std::string modelName;
};

/// @brief 全メッシュの頂点を囲むAABB(ノードの変換は考慮しない)
/// @return 頂点が1つもなければ false(outMin/outMax は 0)
inline bool CalcModelBounds(const ModelData& model, Vector3& outMin, Vector3& outMax) {
    bool found = false;
    outMin = { 0.0f, 0.0f, 0.0f };
    outMax = { 0.0f, 0.0f, 0.0f };
    for (const Mesh& mesh : model.meshes) {
        for (const Vector3& p : mesh.position) {
            if (!found) {
                outMin = p;
                outMax = p;
                found = true;
                continue;
            }
            outMin = { (std::min)(outMin.x, p.x), (std::min)(outMin.y, p.y), (std::min)(outMin.z, p.z) };
            outMax = { (std::max)(outMax.x, p.x), (std::max)(outMax.y, p.y), (std::max)(outMax.z, p.z) };
        }
    }
    return found;
}

// Animation =======================================================================================

/// @brief アニメーションのキー1つ(時刻と値)
template <typename T>
struct Keyframe {
    float time;
    T value;
};
using KeyframeVector3 = Keyframe<Vector3>;
using KeyframeQuaternion = Keyframe<Quaternion>;

/// @brief 時刻順に並んだキーの列
template<typename T>
struct AnimationCurve {
    std::vector<Keyframe<T>> keyframes;
};

/// @brief 1ノード分の位置・回転・スケールのアニメーション
struct NodeAnimation {
    AnimationCurve<Vector3> position;
    AnimationCurve<Quaternion> rotate;
    AnimationCurve<Vector3> scale;
};

/// @brief アニメーション1つ分。ノード名ごとにアニメーションを持つ
struct Animation {
    float duration;
    std::unordered_map<std::string, NodeAnimation> nodeAnimations;
};
