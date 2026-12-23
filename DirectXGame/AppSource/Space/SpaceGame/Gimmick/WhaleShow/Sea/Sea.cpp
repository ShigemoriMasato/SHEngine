#include "Sea.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <Utility/MatrixFactory.h>
#include <Utility/Operator.h>
#include <algorithm>
#include <cmath>
#include <imgui/imgui.h>

namespace {

	// ============================================================
	// 調整項目の表。ImGui・保存・読み込み・範囲の確認の全てで使う
	// 項目を足すときは、ここに1行足して Data::kVersion を上げる (並び順 = 保存の順)
	// ============================================================
	using Config = OceanSystem::Config;

	struct FloatItem {
		const char* section;	// nullptr でなければ、この項目の前に見出しを出す
		const char* label;
		float Config::* member;
		float step;
		float min;
		float max;
	};

	constexpr FloatItem kFloatItems[] = {
		{ "配置", "半径", &Config::areaRadius, 0.2f, 5.0f, 500.0f },
		{ nullptr, "縁のぼかし", &Config::edgeFade, 0.1f, 0.1f, 100.0f },
		{ nullptr, "現れる速さ", &Config::expandSpeed, 0.1f, 0.1f, 1000.0f },
		{ nullptr, "消える速さ", &Config::shrinkSpeed, 0.1f, 0.1f, 1000.0f },

		{ "波", "波紋の速さ", &Config::waveSpeed, 0.05f, 0.0f, 60.0f },
		{ nullptr, "波の減衰", &Config::waveDamping, 0.01f, 0.0f, 20.0f },
		{ nullptr, "静まる強さ", &Config::waveRestore, 0.01f, 0.0f, 20.0f },
		{ nullptr, "うねりの高さ", &Config::swellHeight, 0.01f, 0.0f, 20.0f },
		{ nullptr, "うねりの間隔", &Config::swellLength, 0.1f, 1.0f, 500.0f },
		{ nullptr, "うねりの速さ", &Config::swellSpeed, 0.01f, 0.0f, 20.0f },
		{ nullptr, "海流 X", &Config::currentX, 0.01f, -20.0f, 20.0f },
		{ nullptr, "海流 Z", &Config::currentZ, 0.01f, -20.0f, 20.0f },

		{ "物体が水を動かす", "追いつく速さ", &Config::bodyPush, 0.1f, 0.0f, 100.0f },
		{ nullptr, "届く距離", &Config::bodyPushRange, 0.05f, 0.1f, 50.0f },
		{ nullptr, "ちぎれる高さ", &Config::maxWaveHeight, 0.05f, 0.1f, 50.0f },
		{ nullptr, "泡の増え方", &Config::foamGain, 0.01f, 0.0f, 10.0f },
		{ nullptr, "泡の消え方", &Config::foamDecay, 0.01f, 0.0f, 20.0f },

		{ "海面の粒", "海面: 大きさ", &Config::surfaceSize, 0.001f, 0.0f, 5.0f },
		{ nullptr, "海面: ばね", &Config::surfaceSpring, 0.01f, 0.0f, 50.0f },
		{ nullptr, "海面: 減衰", &Config::surfaceDamping, 0.01f, 0.0f, 50.0f },
		{ nullptr, "海面: 物体への追従", &Config::surfaceDrag, 0.05f, 0.0f, 100.0f },
		{ nullptr, "海面: 坂を滑る強さ", &Config::surfaceSlope, 0.05f, 0.0f, 100.0f },
		{ nullptr, "海面: 渦の強さ", &Config::surfaceTurbulence, 0.02f, 0.0f, 50.0f },
		{ nullptr, "海面: 引き伸ばし", &Config::surfaceStretch, 0.001f, 0.0f, 1.0f },

		{ "飛沫の動き", "飛沫: 大きさ", &Config::spraySize, 0.001f, 0.0f, 5.0f },
		{ nullptr, "飛沫: 寿命", &Config::sprayLife, 0.02f, 0.1f, 30.0f },
		{ nullptr, "飛沫: 引き伸ばし", &Config::sprayStretch, 0.001f, 0.0f, 1.0f },
		{ nullptr, "飛沫: 重力", &Config::gravity, 0.05f, -50.0f, 100.0f },
		{ nullptr, "飛沫: 空気抵抗", &Config::sprayDrag, 0.01f, 0.0f, 20.0f },
		{ nullptr, "飛沫: 渦の強さ", &Config::sprayTurbulence, 0.05f, 0.0f, 100.0f },
		{ nullptr, "渦の細かさ", &Config::turbulenceScale, 0.005f, 0.01f, 10.0f },
		{ nullptr, "飛沫: 物体への追従", &Config::sprayFriction, 0.05f, 0.0f, 100.0f },
		{ nullptr, "水面を叩く強さ", &Config::impactStrength, 0.0001f, 0.0f, 1.0f },

		{ "飛沫の出し方", "しぶきの量", &Config::splashRate, 5.0f, 0.0f, 20000.0f },
		{ nullptr, "しぶきが出る速さ", &Config::splashMinSpeed, 0.02f, 0.0f, 50.0f },
		{ nullptr, "上へ弾ける強さ", &Config::splashUp, 0.01f, 0.0f, 10.0f },
		{ nullptr, "外へ弾ける強さ", &Config::splashOut, 0.01f, 0.0f, 10.0f },
		{ nullptr, "物体につられる強さ", &Config::splashCarry, 0.01f, 0.0f, 5.0f },
		{ nullptr, "ばらつき", &Config::splashRandom, 0.01f, 0.0f, 5.0f },
		{ nullptr, "流れ落ちる量", &Config::dripRate, 10.0f, 0.0f, 20000.0f },
		{ nullptr, "流れ落ちる時間", &Config::dripTime, 0.02f, 0.01f, 30.0f },
	};

	struct ColorItem {
		const char* label;
		Vector3 Config::* member;
	};

	constexpr ColorItem kColorItems[] = {
		{ "谷の色", &Config::deepColor },
		{ "山の色", &Config::crestColor },
		{ "泡の色", &Config::foamColor },
	};

	// 試し用のカプセルは、軸に沿って球を並べて描く
	constexpr uint32_t kTestBodySpheres = 24;

}

Sea::Sea(SHEngine::BufferContainer* container)
	: ocean_(container, OceanSystem::BuildConfig{}, "Sea") {
	LoadData();
}

void Sea::Initialize(const ModelData* sphere) {
	testBodyRenderer_ = std::make_unique<InstancedModelRenderer>(sphere, kTestBodySpheres);
	testBodyRenderer_->Initialize();
	ocean_.Reset();
}

void Sea::Update(float deltaTime, bool visible) {
	OceanSystem::Config config = data_.ocean;
	config.center = data_.ocean.center * parentMatrix_;
	ocean_.SetConfig(config);
	ocean_.SetVisible(alwaysVisible_ || visible);
	UpdateTestBody(deltaTime);
}

Matrix4x4 Sea::GetWorldMatrix() const {
	return Matrix::MakeTranslationMatrix(data_.ocean.center) * parentMatrix_;
}

void Sea::UpdateTestBody(float deltaTime) {
	TestBody& body = testBody_;
	testBodyInstances_.clear();

	if (body.enabled) {
		Vector3 position = body.offset;
		float pitch = body.pitch;

		if (body.isLeaping) {
			// 放物線。深さ -leapDepth から始まり、頂点が leapHeight になる初速を求める
			const float rise = body.leapHeight + body.leapDepth;
			const float upSpeed = std::sqrt(2.0f * body.leapGravity * rise);
			const float duration = 2.0f * upSpeed / body.leapGravity;
			const float forwardSpeed = body.leapDistance / duration;

			body.leapTime += deltaTime;
			if (body.leapTime >= duration) {
				body.leapTime = 0.0f;
				body.isLeaping = body.leapLoop;
				// 始まりの位置へ飛ぶので、速度を引き継がない
				ocean_.RemoveBody(kTestBodyIndex);
			}

			const float t = body.leapTime;
			const float forward = forwardSpeed * t - 0.5f * body.leapDistance;
			position = {
				body.offset.x + std::sin(body.yaw) * forward,
				-body.leapDepth + upSpeed * t - 0.5f * body.leapGravity * t * t,
				body.offset.z + std::cos(body.yaw) * forward };
			// 頭は進む向き
			pitch = std::atan2(upSpeed - body.leapGravity * t, forwardSpeed);
		}

		const Vector3 direction = {
			std::cos(pitch) * std::sin(body.yaw),
			std::sin(pitch),
			std::cos(pitch) * std::cos(body.yaw) };
		const Vector3 center = ocean_.GetConfig().center + position;
		const Vector3 half = direction * (0.5f * body.length);

		// 跳ね終わって止まるフレームは、動かす位置へ瞬間移動するので置かない (次のフレームから置く)
		const bool finished = !body.isLeaping && wasLeaping_;
		if (!finished) {
			ocean_.SetBody(kTestBodyIndex, { center + half, center - half, body.radius });
		}
		wasLeaping_ = body.isLeaping;

		if (testBodyRenderer_) {
			const float scale = body.radius / testBodyRenderer_->GetModelRadius();
			for (uint32_t i = 0; i < kTestBodySpheres; ++i) {
				const float t = float(i) / float(kTestBodySpheres - 1) * 2.0f - 1.0f;
				ModelInstance& instance = testBodyInstances_.emplace_back();
				instance.world = Matrix::MakeScaleTranslationMatrix(scale, center + half * t);
				instance.color = { 0.10f, 0.14f, 0.20f, 1.0f };
			}
		}
	} else {
		ocean_.RemoveBody(kTestBodyIndex);
		wasLeaping_ = false;
	}

	if (testBodyRenderer_) {
		testBodyRenderer_->SetInstances(testBodyInstances_);
	}
}

void Sea::Draw(DCC* dcc, const Camera* camera) {
	if (testBodyRenderer_) {
		testBodyRenderer_->Draw(dcc, camera);
	}
}

// ============================================================
// ImGui
// ============================================================

void Sea::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("保存")) {
		SaveData();
	}
	ImGui::SameLine();
	if (ImGui::Button("読み込み")) {
		LoadData();
	}
	ImGui::SameLine();
	if (ImGui::Button("既定値に戻す")) {
		data_ = Data{};
	}
	ImGui::SameLine();
	if (ImGui::Button("海を静める")) {
		ocean_.Reset();
	}
	ImGui::Text("このフレームの飛沫: %u", ocean_.GetEmitCount());
	ImGui::Checkbox("エリアに関係なく出す", &alwaysVisible_);
	ImGui::SetItemTooltip("見た目の調整用。保存しない");

	if (ImGui::CollapsingHeader("試し用のカプセル (保存しない)", ImGuiTreeNodeFlags_DefaultOpen)) {
		TestBody& body = testBody_;
		ImGui::PushID("TestBody");
		ImGui::Checkbox("置く", &body.enabled);
		ImGui::SameLine();
		if (ImGui::Button("跳ねさせる")) {
			body.enabled = true;
			body.isLeaping = true;
			body.leapTime = 0.0f;
			// 始まりの位置へ飛ぶので、速度を引き継がない
			ocean_.RemoveBody(kTestBodyIndex);
		}
		ImGui::SameLine();
		ImGui::Checkbox("くり返す", &body.leapLoop);

		ImGui::DragFloat3("位置", &body.offset.x, 0.1f);
		ImGui::SetItemTooltip("海の中心から。ドラッグした速さで水が動く");
		ImGui::SliderAngle("上下の向き", &body.pitch, -90.0f, 90.0f);
		ImGui::SliderAngle("左右の向き", &body.yaw, -180.0f, 180.0f);
		ImGui::DragFloat("長さ", &body.length, 0.05f, 0.0f, 100.0f);
		ImGui::DragFloat("太さ(半径)", &body.radius, 0.02f, 0.1f, 30.0f);
		ImGui::DragFloat("跳ねる高さ", &body.leapHeight, 0.05f, 0.0f, 100.0f);
		ImGui::DragFloat("潜る深さ", &body.leapDepth, 0.05f, 1.0f, 100.0f);
		ImGui::DragFloat("跳ねる距離", &body.leapDistance, 0.1f, 0.0f, 300.0f);
		ImGui::DragFloat("跳ねる重力", &body.leapGravity, 0.05f, 0.5f, 100.0f);
		ImGui::SetItemTooltip("小さいほど、ゆっくり跳ねて大きく見える");
		ImGui::PopID();
	}

	if (ImGui::CollapsingHeader("海", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::DragFloat3("中心", &data_.ocean.center.x, 0.1f);
		ImGui::SetItemTooltip("インタラクトエリアの底の中心から。Y は静かなときの水面の高さ");
		for (const FloatItem& item : kFloatItems) {
			if (item.section) {
				ImGui::SeparatorText(item.section);
			}
			ImGui::DragFloat(item.label, &(data_.ocean.*item.member), item.step, item.min, item.max, "%.4g", ImGuiSliderFlags_AlwaysClamp);
		}
		ImGui::SeparatorText("色");
		for (const ColorItem& item : kColorItems) {
			ImGui::ColorEdit3(item.label, &(data_.ocean.*item.member).x, ImGuiColorEditFlags_Float);
		}
	}
#endif
}

// ============================================================
// 保存
// ============================================================

bool Sea::SaveData() const {
	return ConfigFile::Save(Data::kFileName, data_);
}

bool Sea::LoadData() {
	return ConfigFile::Load(Data::kFileName, data_);
}

Sea::Data::Data() {
	// 海のほとりにインタラクトエリアが来るように、横に離して置く
	ocean.center = { 63.0f, 0.5f, 0.0f };
}

void Sea::Data::Save(BinaryManager& manager) const {
	manager.Register(kVersion);
	manager.Register(ocean.center);
	for (const FloatItem& item : kFloatItems) {
		manager.Register(ocean.*item.member);
	}
	for (const ColorItem& item : kColorItems) {
		manager.Register(ocean.*item.member);
	}
}

bool Sea::Data::Load(BinaryManager& manager) {
	uint32_t version = 0;
	if (!ConfigFile::ReadVersion(manager, 1, kVersion, version)) {
		return false;
	}
	const Vector3 defaultCenter = ocean.center;
	manager.Reverse(ocean.center);
	if (version < 2) {
		// ワールド座標は引き継げないので、既定の位置に置き直す
		ocean.center = defaultCenter;
	}
	for (const FloatItem& item : kFloatItems) {
		manager.Reverse(ocean.*item.member);
	}
	for (const ColorItem& item : kColorItems) {
		manager.Reverse(ocean.*item.member);
	}
	return true;
}

void Sea::Data::Validate() {
	const Data d{};
	auto sanitize3 = [](Vector3& v, const Vector3& fallback, float min, float max) {
		v.x = ConfigFile::Sanitize(v.x, min, max, fallback.x);
		v.y = ConfigFile::Sanitize(v.y, min, max, fallback.y);
		v.z = ConfigFile::Sanitize(v.z, min, max, fallback.z);
	};

	sanitize3(ocean.center, d.ocean.center, -1.0e6f, 1.0e6f);
	for (const FloatItem& item : kFloatItems) {
		ocean.*item.member = ConfigFile::Sanitize(ocean.*item.member, item.min, item.max, d.ocean.*item.member);
	}
	for (const ColorItem& item : kColorItems) {
		sanitize3(ocean.*item.member, d.ocean.*item.member, 0.0f, 10.0f);
	}
}
