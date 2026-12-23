#include "SpaceCameraController.h"
#include <Space/SpaceGame/Common/SpaceInput.h>
#include <Tool/Binary/ConfigFile.h>
#include <Utility/MyMath.h>
#include <Tool/Logger/Logger.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <imgui/imgui.h>

namespace {

	const Logger& GetCameraLogger() {
		static const Logger logger = GetLogger("SpaceCamera");
		return logger;
	}

	/// @brief 旧形式(v1)の SpaceCameraConfig.bin を読み、操作系は config へ、見た目は profile へ移す
	// 旧形式(v1)の設定ファイルを読む。プロファイル導入前の形式との互換用
	bool LoadLegacyConfigV1(SpaceCameraConfig& config, CameraProfile& profile) {
		BinaryManager file;
		if (!file.Boot(SpaceCameraConfig::kFileName)) {
			return false;
		}
		if (!ConfigFile::ReadVersion(file, 1)) {
			return false;
		}

		SpaceCameraConfig loadedConfig{};
		CameraProfile loadedProfile{};
		file.Reverse(loadedProfile.distance);
		file.Reverse(loadedConfig.mouseSensitivity);
		file.Reverse(loadedConfig.stickSensitivity);
		file.Reverse(loadedProfile.minPitch);
		file.Reverse(loadedProfile.maxPitch);
		file.Reverse(loadedProfile.followSharpness);
		file.Reverse(loadedProfile.fovY);
		file.Reverse(loadedConfig.nearClip);
		file.Reverse(loadedConfig.farClip);
		file.Reverse(loadedConfig.invertY);
		file.Reverse(loadedConfig.mouseLookOnRightClick);
		if (file.IsFailed()) {
			return false;
		}

		loadedConfig.Validate();
		loadedProfile.Validate();
		config = loadedConfig;
		profile = loadedProfile;
		return true;
	}

	float LerpFloat(float a, float b, float t) {
		return a + (b - a) * t;
	}
}

// ================================================================
// SpaceCameraConfig
// ================================================================

void SpaceCameraConfig::Save(BinaryManager& manager) const {
	manager.Register(kVersion);
	manager.Register(mouseSensitivity);
	manager.Register(stickSensitivity);
	manager.Register(nearClip);
	manager.Register(farClip);
	manager.Register(invertY);
	manager.Register(mouseLookOnRightClick);
}

bool SpaceCameraConfig::Load(BinaryManager& manager) {
	if (!ConfigFile::ReadVersion(manager, kVersion)) {
		return false;
	}
	manager.Reverse(mouseSensitivity);
	manager.Reverse(stickSensitivity);
	manager.Reverse(nearClip);
	manager.Reverse(farClip);
	manager.Reverse(invertY);
	manager.Reverse(mouseLookOnRightClick);
	return true;
}

void SpaceCameraConfig::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::DragFloat("Mouse Sensitivity", &mouseSensitivity, 0.0001f, 0.0f, 0.1f, "%.4f");
	ImGui::DragFloat("Stick Sensitivity", &stickSensitivity, 0.01f, 0.0f, 20.0f);
	ImGui::DragFloat("Near Clip", &nearClip, 0.01f, 0.01f, 10.0f);
	ImGui::DragFloat("Far Clip", &farClip, 1.0f, 10.0f, 100000.0f);
	ImGui::Checkbox("Invert Y", &invertY);
	ImGui::Checkbox("Mouse Look On Right Click", &mouseLookOnRightClick);
#endif
}

void SpaceCameraConfig::Validate() {
	const SpaceCameraConfig defaults{};
	mouseSensitivity = ConfigFile::Sanitize(mouseSensitivity, 0.0f, 0.1f, defaults.mouseSensitivity);
	stickSensitivity = ConfigFile::Sanitize(stickSensitivity, 0.0f, 20.0f, defaults.stickSensitivity);
	nearClip = ConfigFile::Sanitize(nearClip, 0.01f, 10.0f, defaults.nearClip);
	farClip = ConfigFile::Sanitize(farClip, 10.0f, 100000.0f, defaults.farClip);
	farClip = std::max(farClip, nearClip + 1.0f);
}

// ================================================================
// SpaceCameraController
// ================================================================

SpaceCameraController::SpaceCameraController(SHEngine::Input* input) {
	debugCamera_.Initialize(input);
	outputCamera_ = &camera_;
}

void SpaceCameraController::Initialize(const Vector2& screenSize, const Vector3& target) {
	// 旧形式(v1)の設定しか無い場合は、その値から操作系と Default プロファイルを作る
	CameraProfile legacyProfile{};
	bool hasLegacy = false;
	if (!ConfigFile::Load(SpaceCameraConfig::kFileName, config_)) {
		hasLegacy = LoadLegacyConfigV1(config_, legacyProfile);
	}
	if (!profiles_.Load()) {
		profiles_.Reset(hasLegacy ? legacyProfile : CameraProfile{});
	}

	screenSize_ = { std::max(screenSize.x, 1.0f), std::max(screenSize.y, 1.0f) };
	focus_ = target;
	yaw_ = 0.0f;

	activeIndex_ = 0;
	previousIndex_ = 0;
	blending_ = false;
	const CameraProfile& profile = profiles_.Get(activeIndex_);
	view_ = ToViewState(profile);
	pitch_ = std::clamp(profile.overridePitch ? profile.pitch : 0.3f, view_.minPitch, view_.maxPitch);

	ApplyProjection();
	ApplyMatrix();
}

void SpaceCameraController::Warp(const Vector3& target, float yaw, float pitch) {
	focus_ = target;
	yaw_ = std::remainder(yaw, 2.0f * std::numbers::pi_v<float>);
	pitch_ = std::clamp(pitch, view_.minPitch, view_.maxPitch);
	ApplyMatrix();
}

void SpaceCameraController::Update(float deltaTime, const Vector3& target, const SpaceInput& input) {
	// ImGuiで範囲外の値が入っても破綻しないよう、毎フレーム検証する
	config_.Validate();
	profiles_.Validate();

	UpdatePingPong(deltaTime);

	// 視点回転: マウスは移動量(ピクセル)、スティックは傾き×時間
	const float ySign = config_.invertY ? -1.0f : 1.0f;
	const float yawDelta = input.lookMouse.x * config_.mouseSensitivity
		+ input.lookStick.x * config_.stickSensitivity * deltaTime;
	// マウスは下移動(+Y)で見下ろし、スティックは上倒し(+Y)で見上げ
	const float pitchDelta = (input.lookMouse.y * config_.mouseSensitivity
		- input.lookStick.y * config_.stickSensitivity * deltaTime) * ySign;

	yaw_ += yawDelta;
	// 長時間回し続けても精度が落ちないよう [-π, π] に収める
	constexpr float kPi = std::numbers::pi_v<float>;
	yaw_ = std::remainder(yaw_, 2.0f * kPi);

	// ピッチを強制する補完中は、プレイヤーの上下操作を受け付けない
	if (!(blending_ && blendPitch_)) {
		pitch_ += pitchDelta;
	}

	UpdateView(deltaTime);
	pitch_ = std::clamp(pitch_, view_.minPitch, view_.maxPitch);

	// フレームレートに依存しない指数補間で注視点を追従させる
	const float t = 1.0f - std::exp(-view_.followSharpness * deltaTime);
	focus_ = focus_ + (target - focus_) * t;

	UpdateShake(deltaTime);

	ApplyProjection();
	ApplyMatrix();

	debugCamera_.Update();
}

bool SpaceCameraController::SetProfile(const std::string& name) {
	const int index = profiles_.Find(name);
	if (index < 0) {
		GetCameraLogger()->warn("Camera profile not found: {}", name);
		return false;
	}
	if (index == activeIndex_) {
		return true;
	}
	StartTransitionWithProfileSetting(index);
	return true;
}

bool SpaceCameraController::SetProfile(const std::string& name, float blendSeconds) {
	const int index = profiles_.Find(name);
	if (index < 0) {
		GetCameraLogger()->warn("Camera profile not found: {}", name);
		return false;
	}
	if (index == activeIndex_) {
		return true;
	}
	StartTransition(index, blendSeconds > 0.0f, blendSeconds, profiles_.Get(index).easing);
	return true;
}

void SpaceCameraController::ResizeScreen(const Vector2& screenSize) {
	screenSize_ = screenSize;
}

void SpaceCameraController::Shake(float amplitude, float duration, float frequency) {
	if (amplitude <= 0.0f || duration <= 0.0f) {
		return;
	}
	// 今の揺れの残りの強さ
	const float remaining = shakeDuration_ > 0.0f
		? shakeAmplitude_ * std::max(0.0f, 1.0f - shakeTime_ / shakeDuration_)
		: 0.0f;
	if (amplitude < remaining) {
		return;
	}
	shakeAmplitude_ = amplitude;
	shakeDuration_ = duration;
	shakeFrequency_ = frequency;
	shakeTime_ = 0.0f;
	// 揺れごとに波形をずらす
	shakeSeed_ += 17.31f;
}

void SpaceCameraController::UpdateShake(float deltaTime) {
	if (shakeDuration_ <= 0.0f || shakeTime_ >= shakeDuration_) {
		shakeOffset_ = {};
		return;
	}
	shakeTime_ += deltaTime;
	const float t = std::clamp(shakeTime_ / shakeDuration_, 0.0f, 1.0f);
	// 2乗で減衰させ、最後は滑らかに止める
	const float decay = (1.0f - t) * (1.0f - t);
	const float strength = shakeAmplitude_ * decay;

	// 周波数の違う sin を重ねて、規則的に見えない揺れにする
	const float phase = shakeTime_ * shakeFrequency_ * 2.0f * std::numbers::pi_v<float>;
	const float s = shakeSeed_;
	shakeOffset_ = {
		(std::sin(phase + s) * 0.6f + std::sin(phase * 1.73f + s * 2.1f) * 0.4f) * strength,
		(std::sin(phase * 1.31f + s * 1.7f) * 0.6f + std::sin(phase * 2.27f + s * 0.3f) * 0.4f) * strength,
		std::sin(phase * 0.87f + s * 3.1f) * strength * 0.3f
	};
}

void SpaceCameraController::SwapDebugCamera() {
	if (outputCamera_ == &camera_) {
		outputCamera_ = &debugCamera_;
		return;
	}
	outputCamera_ = &camera_;
}

void SpaceCameraController::SaveConfig() const {
	ConfigFile::Save(SpaceCameraConfig::kFileName, config_);
	profiles_.Save();
}

SpaceCameraController::ViewState SpaceCameraController::ToViewState(const CameraProfile& profile) {
	ViewState state;
	state.distance = profile.distance;
	state.fovY = profile.fovY;
	state.focusOffset = profile.focusOffset;
	state.followSharpness = profile.followSharpness;
	state.minPitch = profile.minPitch;
	state.maxPitch = profile.maxPitch;
	return state;
}

SpaceCameraController::ViewState SpaceCameraController::LerpViewState(const ViewState& from, const ViewState& to, float t) {
	ViewState state;
	// 距離は比率で縮む方が自然に見える(10→2 の寄りが終盤だけ急にならない)ため対数空間で補間する
	const float logDistance = LerpFloat(std::log(std::max(from.distance, 0.1f)), std::log(std::max(to.distance, 0.1f)), t);
	state.distance = std::clamp(std::exp(logDistance), 0.1f, 500.0f);
	// Back 系のイージングで範囲を超えても破綻しないよう Clamp する
	state.fovY = std::clamp(LerpFloat(from.fovY, to.fovY, t), 0.1f, 2.5f);
	state.focusOffset = from.focusOffset + (to.focusOffset - from.focusOffset) * t;
	state.followSharpness = std::clamp(LerpFloat(from.followSharpness, to.followSharpness, t), 0.1f, 100.0f);
	state.minPitch = std::clamp(LerpFloat(from.minPitch, to.minPitch, t), -1.55f, 0.0f);
	state.maxPitch = std::clamp(LerpFloat(from.maxPitch, to.maxPitch, t), 0.0f, 1.55f);
	return state;
}

void SpaceCameraController::StartTransition(int index, bool blend, float duration, EaseType easing) {
	if (index < 0 || index >= profiles_.Count()) {
		return;
	}
	const CameraProfile& profile = profiles_.Get(index);

	if (index != activeIndex_) {
		previousIndex_ = activeIndex_;
	}
	blendFromIndex_ = activeIndex_;
	activeIndex_ = index;

	// 補完途中で切り替えても飛ばないよう、プロファイルではなく「今の値」から始める
	blendFrom_ = view_;
	blendPitchFrom_ = pitch_;
	blendPitch_ = profile.overridePitch;

	if (!blend || duration <= 0.0f) {
		blending_ = false;
		view_ = ToViewState(profile);
		if (profile.overridePitch) {
			pitch_ = profile.pitch;
		}
		return;
	}

	blending_ = true;
	blendTime_ = 0.0f;
	blendDuration_ = duration;
	blendEasing_ = easing;
}

void SpaceCameraController::StartTransitionWithProfileSetting(int index) {
	if (index < 0 || index >= profiles_.Count()) {
		return;
	}
	const CameraProfile& profile = profiles_.Get(index);
	StartTransition(index, profile.blendEnabled, profile.blendDuration, profile.easing);
}

void SpaceCameraController::UpdateView(float deltaTime) {
	// 補完先はコピーではなく毎フレームプロファイルから取るので、ImGuiでの編集が補完中でも即時に反映される
	const CameraProfile& profile = profiles_.Get(activeIndex_);
	const ViewState target = ToViewState(profile);

	if (!blending_) {
		view_ = target;
		return;
	}

	blendTime_ += deltaTime;
	const float t = blendDuration_ > 0.0f ? std::clamp(blendTime_ / blendDuration_, 0.0f, 1.0f) : 1.0f;
	const float eased = t >= 1.0f ? 1.0f : Apply(t, blendEasing_);

	view_ = LerpViewState(blendFrom_, target, eased);
	if (blendPitch_) {
		pitch_ = LerpFloat(blendPitchFrom_, profile.pitch, eased);
	}

	if (t >= 1.0f) {
		blending_ = false;
	}
}

void SpaceCameraController::UpdatePingPong(float deltaTime) {
	if (!pingPongEnabled_) {
		return;
	}
	pingPongTimer_ += deltaTime;
	if (pingPongTimer_ < pingPongInterval_) {
		return;
	}
	pingPongTimer_ = 0.0f;
	const int next = activeIndex_ == pingPongA_ ? pingPongB_ : pingPongA_;
	StartTransitionWithProfileSetting(next);
}

void SpaceCameraController::OnProfileRemoved(int index) {
	// 削除された番号は 0(Default)へ、それより後ろは1つ詰める
	auto fix = [index](int& value, int removedValue) {
		if (value == index) {
			value = removedValue;
		} else if (value > index) {
			--value;
		}
	};

	const bool activeRemoved = activeIndex_ == index;
	fix(activeIndex_, 0);
	fix(previousIndex_, 0);
	fix(blendFromIndex_, -1);
	fix(pingPongA_, 0);
	fix(pingPongB_, 0);
	fix(selectedIndex_, std::max(index - 1, 0));
	nameBufferIndex_ = -1;

	// アクティブを消した場合は Default へ即時に戻す
	if (activeRemoved) {
		const CameraProfile& profile = profiles_.Get(activeIndex_);
		blending_ = false;
		view_ = ToViewState(profile);
		if (profile.overridePitch) {
			pitch_ = profile.pitch;
		}
	}
}

void SpaceCameraController::ReloadFromFile() {
	const std::string activeName = GetActiveProfileName();

	bool configLoaded = ConfigFile::Load(SpaceCameraConfig::kFileName, config_);
	bool profilesLoaded = profiles_.Load();

	const int found = profiles_.Find(activeName);
	activeIndex_ = found >= 0 ? found : 0;

	const int last = profiles_.Count() - 1;
	previousIndex_ = std::clamp(previousIndex_, 0, last);
	pingPongA_ = std::clamp(pingPongA_, 0, last);
	pingPongB_ = std::clamp(pingPongB_, 0, last);
	selectedIndex_ = std::clamp(selectedIndex_, 0, last);
	blendFromIndex_ = -1;
	nameBufferIndex_ = -1;

	blending_ = false;
	view_ = ToViewState(profiles_.Get(activeIndex_));

	if (configLoaded && profilesLoaded) {
		saveMessage_ = "Reverted from file.";
	} else {
		saveMessage_ = "Revert: some files were missing or invalid (kept current values).";
	}
}

void SpaceCameraController::DrawImGui() {
#ifdef USE_IMGUI
	DrawStatusImGui();
	DrawProfilesImGui();
	DrawPingPongImGui();

	if (ImGui::CollapsingHeader("Input")) {
		config_.DrawImGui();
	}

	ImGui::Separator();
	if (ImGui::Button("Save")) {
		const bool configSaved = ConfigFile::Save(SpaceCameraConfig::kFileName, config_);
		const bool profilesSaved = profiles_.Save();
		saveMessage_ = configSaved && profilesSaved ? "Saved." : "Save failed.";
	}
	ImGui::SameLine();
	if (ImGui::Button("Revert")) {
		ReloadFromFile();
	}
	if (!saveMessage_.empty()) {
		ImGui::SameLine();
		ImGui::TextUnformatted(saveMessage_.c_str());
	}
#endif
}

void SpaceCameraController::DrawStatusImGui() {
#ifdef USE_IMGUI
	if (!ImGui::CollapsingHeader("Status", ImGuiTreeNodeFlags_DefaultOpen)) {
		return;
	}

	ImGui::Text("Active : %s", GetActiveProfileName().c_str());
	if (blending_) {
		const char* fromName = blendFromIndex_ >= 0 ? profiles_.Get(blendFromIndex_).name.c_str() : "(removed)";
		ImGui::Text("Blend  : %s -> %s", fromName, GetActiveProfileName().c_str());
		const float progress = blendDuration_ > 0.0f ? std::clamp(blendTime_ / blendDuration_, 0.0f, 1.0f) : 1.0f;
		char overlay[32];
		std::snprintf(overlay, sizeof(overlay), "%.2f / %.2f s", std::min(blendTime_, blendDuration_), blendDuration_);
		ImGui::ProgressBar(progress, ImVec2(-FLT_MIN, 0.0f), overlay);
	} else {
		ImGui::TextUnformatted("Blend  : -");
	}
	ImGui::Text("Distance: %.2f  FovY: %.3f", view_.distance, view_.fovY);
	ImGui::Text("Yaw: %.3f  Pitch: %.3f", yaw_, pitch_);
	if (ImGui::Button("Reset Rotation")) {
		const CameraProfile& profile = profiles_.Get(activeIndex_);
		yaw_ = 0.0f;
		pitch_ = std::clamp(profile.overridePitch ? profile.pitch : 0.3f, view_.minPitch, view_.maxPitch);
	}
#endif
}

void SpaceCameraController::DrawProfilesImGui() {
#ifdef USE_IMGUI
	if (!ImGui::CollapsingHeader("Profiles", ImGuiTreeNodeFlags_DefaultOpen)) {
		return;
	}

	selectedIndex_ = std::clamp(selectedIndex_, 0, profiles_.Count() - 1);

	// ================- 一覧 -================
	const float listHeight = ImGui::GetTextLineHeightWithSpacing() * 6.0f;
	if (ImGui::BeginListBox("##CameraProfiles", ImVec2(-FLT_MIN, listHeight))) {
		for (int i = 0; i < profiles_.Count(); ++i) {
			ImGui::PushID(i);
			std::string label = profiles_.Get(i).name;
			if (i == activeIndex_) {
				label += "  [active]";
			}
			if (ImGui::Selectable(label.c_str(), i == selectedIndex_)) {
				selectedIndex_ = i;
			}
			// ダブルクリックでそのまま補完付きで切り替える
			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				StartTransitionWithProfileSetting(i);
			}
			ImGui::PopID();
		}
		ImGui::EndListBox();
	}

	if (ImGui::Button("Add")) {
		CameraProfile profile{};
		profile.name = "Profile";
		const int added = profiles_.Add(profile);
		if (added >= 0) {
			selectedIndex_ = added;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Duplicate")) {
		const int added = profiles_.Add(profiles_.Get(selectedIndex_));
		if (added >= 0) {
			selectedIndex_ = added;
		}
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(selectedIndex_ == 0);
	if (ImGui::Button("Delete")) {
		const int removed = selectedIndex_;
		if (profiles_.Remove(removed)) {
			OnProfileRemoved(removed);
		}
	}
	ImGui::EndDisabled();

	// ================- 選択中のプロファイル -================
	ImGui::SeparatorText("Selected Profile");
	CameraProfile& profile = profiles_.Get(selectedIndex_);

	if (nameBufferIndex_ != selectedIndex_) {
		std::snprintf(nameBuffer_, sizeof(nameBuffer_), "%s", profile.name.c_str());
		nameBufferIndex_ = selectedIndex_;
	}
	ImGui::BeginDisabled(selectedIndex_ == 0);
	ImGui::InputText("Name", nameBuffer_, sizeof(nameBuffer_));
	if (ImGui::IsItemDeactivatedAfterEdit()) {
		profiles_.Rename(selectedIndex_, nameBuffer_);
		// 重複などで調整された名前を表示し直す
		nameBufferIndex_ = -1;
	}
	ImGui::EndDisabled();
	if (selectedIndex_ == 0) {
		ImGui::SetItemTooltip("Default cannot be renamed or deleted.");
	}

	profile.DrawImGui();

	// ================- テスト -================
	ImGui::SeparatorText("Test");
	if (ImGui::Button("Apply")) {
		StartTransitionWithProfileSetting(selectedIndex_);
	}
	ImGui::SetItemTooltip("Switch to the selected profile using its blend settings.");
	ImGui::SameLine();
	if (ImGui::Button("Apply Instant")) {
		StartTransition(selectedIndex_, false, 0.0f, profile.easing);
	}
	ImGui::SameLine();
	if (ImGui::Button("Back")) {
		StartTransitionWithProfileSetting(previousIndex_);
	}
	ImGui::SetItemTooltip("Switch to the previous profile (%s).", profiles_.Get(previousIndex_).name.c_str());
#endif
}

void SpaceCameraController::DrawPingPongImGui() {
#ifdef USE_IMGUI
	if (!ImGui::CollapsingHeader("Ping-Pong Test")) {
		return;
	}

	if (ImGui::Checkbox("Enabled", &pingPongEnabled_) && pingPongEnabled_) {
		// 開始時は A へ向かい、そこから interval ごとに往復する
		pingPongTimer_ = 0.0f;
		StartTransitionWithProfileSetting(pingPongA_);
	}
	DrawProfileCombo("A", pingPongA_);
	DrawProfileCombo("B", pingPongB_);
	ImGui::DragFloat("Interval (sec)", &pingPongInterval_, 0.05f, 0.1f, 30.0f);
	pingPongInterval_ = ConfigFile::Sanitize(pingPongInterval_, 0.1f, 30.0f, 2.0f);
	if (pingPongEnabled_) {
		ImGui::Text("Next switch in %.2f s", std::max(pingPongInterval_ - pingPongTimer_, 0.0f));
	}
#endif
}

bool SpaceCameraController::DrawProfileCombo(const char* label, int& index) const {
	bool changed = false;
#ifdef USE_IMGUI
	index = std::clamp(index, 0, profiles_.Count() - 1);
	if (ImGui::BeginCombo(label, profiles_.Get(index).name.c_str())) {
		for (int i = 0; i < profiles_.Count(); ++i) {
			ImGui::PushID(i);
			const bool selected = i == index;
			if (ImGui::Selectable(profiles_.Get(i).name.c_str(), selected)) {
				index = i;
				changed = true;
			}
			if (selected) {
				ImGui::SetItemDefaultFocus();
			}
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
#endif
	return changed;
}

void SpaceCameraController::ApplyProjection() {
	PerspectiveFovDesc desc;
	desc.SetValue(screenSize_.x, screenSize_.y, view_.fovY, config_.nearClip, config_.farClip);
	camera_.SetProjectionMatrix(desc);
}

void SpaceCameraController::ApplyMatrix() {
	// ヨー・ピッチからカメラの前方向を求め、注視点から後方へ distance 離れた位置に置く
	const float cosPitch = std::cos(pitch_);
	const Vector3 forward = {
		std::sin(yaw_) * cosPitch,
		-std::sin(pitch_),
		std::cos(yaw_) * cosPitch
	};

	// focusOffset はヨーだけで回す(ピッチで上下にぶれないよう、水平の右・前とワールド上を基準にする)
	const Vector3 rightFlat = { std::cos(yaw_), 0.0f, -std::sin(yaw_) };
	const Vector3 forwardFlat = { std::sin(yaw_), 0.0f, std::cos(yaw_) };
	const Vector3 lookAt = focus_
		+ rightFlat * view_.focusOffset.x
		+ Vector3{ 0.0f, view_.focusOffset.y, 0.0f }
		+ forwardFlat * view_.focusOffset.z;
	const Vector3 baseEye = lookAt - forward * view_.distance;

	// 左手系・行ベクトル規約のLookAt(ピッチは±90°未満に制限しているので、ワールド上方向との外積は潰れない)
	Vector3 right = { 1.0f, 0.0f, 0.0f };
	MyMath::TryNormalize(MyMath::cross({ 0.0f, 1.0f, 0.0f }, forward), right);
	const Vector3 up = MyMath::cross(forward, right);

	// カメラシェイク: 向きは変えず、視点を画面の右・上方向へずらす
	const Vector3 eye = baseEye + right * shakeOffset_.x + up * shakeOffset_.y + forward * shakeOffset_.z;

	const Matrix4x4 view = {
		right.x, up.x, forward.x, 0.0f,
		right.y, up.y, forward.y, 0.0f,
		right.z, up.z, forward.z, 0.0f,
		-MyMath::dot(right, eye), -MyMath::dot(up, eye), -MyMath::dot(forward, eye), 1.0f
	};

	// SetTransform は行列しか更新しないので、GetPosition 用に位置も渡す
	camera_.SetPosition(eye);
	camera_.SetTransform(view);
	camera_.MakeMatrix();
}
