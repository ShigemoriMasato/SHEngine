#include "WhaleShow.h"
#include <Assets/Model/ModelManager.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>
#include <Space/SpaceGame/Common/InteractAreaNames.h>
#include <Space/SpaceGame/Camera/SpaceCameraController.h>
#include <imgui/imgui.h>

namespace {
	// 既定の配置(底の中心, 半径, 高さ)。Editorで保存した配置があればそちらを使う
	const CylinderShape kDefaultArea({ 27.0f, -5.5f, 60.0f }, 4.0f, 10.5f);
}

WhaleShow::WhaleShow(SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger)
	: areaTrigger_(areaTrigger)
	, sea_(container->CreateChild("Sea"))
	, whale_(container->CreateChild("Whale")) {}

void WhaleShow::OnInitialize(const GimmickInitContext& context) {
	area_.Register(context.interactArea, InteractAreaName::kWhale, kDefaultArea);
	sea_.Initialize(context.modelManager->GetModelData(SHEngine::TestModel::Sphere));
	whale_.Initialize(context.modelManager);

	// 保存したキューはエディタが読み込んでいる。まだ無ければ空のアイテムができる
	soundEditor_.EnsureItem(kSoundItem);
	soundPlayer_.SetAsset(*soundEditor_.GetAsset(kSoundItem));
}

void WhaleShow::StartWhale() {
	whale_.Start(sea_.GetOcean());
	soundPlayer_.Reset();
}

void WhaleShow::OnInteract([[maybe_unused]] const GimmickUpdateContext& context) {
	StartWhale();
}

void WhaleShow::OnReset([[maybe_unused]] const GimmickUpdateContext& context) {
	whale_.Stop(sea_.GetOcean());
}

bool WhaleShow::OnLoadState([[maybe_unused]] BinaryManager& file) {
	// 遊んでいる途中で読み込んだときも、待機中に揃える
	whale_.Stop(sea_.GetOcean());
	return true;
}

void WhaleShow::OnUpdate(const GimmickUpdateContext& context) {
	const float deltaTime = context.deltaTime;

	// 前のフレームにエディタのタイムラインが押されていたら、クジラをその時刻へ動かす (再生中だけ)
	float seekTime = 0.0f;
	if (soundEditor_.ConsumeSeekRequest(seekTime)) {
		whale_.Seek(seekTime);
	}

	sea_.SetParentMatrix(area_.GetMatrix());
	// 途中でエリアから出ても、クジラが潜り終わるまでは海を残す
	sea_.Update(deltaTime, whale_.IsPlaying() || areaTrigger_->IsInside(AreaTriggerName::kWhale));
	whale_.SetParentMatrix(sea_.GetWorldMatrix());
	switch (whale_.Update(deltaTime, sea_.GetOcean())) {
	case Whale::Event::Breach:
		context.camera.Shake(0.12f, 0.9f, 14.0f);
		break;
	case Whale::Event::Landing:
		context.camera.Shake(0.4f, 1.0f, 12.0f);
		break;
	default:
		break;
	}
	UpdateSound(deltaTime);

	// 再生中は枯れて見せる。潜り終わるか、消されたら元に戻る
	area_.SetState(whale_.IsPlaying()
		? InteractAreaSystem::State::WaitInitialize : InteractAreaSystem::State::Active);
}

void WhaleShow::UpdateSound(float deltaTime) {
	soundEditor_.Update(deltaTime);
	soundEditor_.SetDurationHint(whale_.GetDuration());

#ifdef USE_IMGUI
	// 編集した内容をすぐ聞けるように、エディタのキューを使う
	if (const SoundCueAsset* asset = soundEditor_.GetAsset(kSoundItem); asset && !(*asset == soundPlayer_.GetAsset())) {
		soundPlayer_.SetAsset(*asset);
	}
#endif

	if (!whale_.IsPlaying()) {
		return;
	}
	// 一時停止中にスライダーで動かしたときは、通り過ぎたキューを鳴らさない
	if (whale_.IsPaused()) {
		soundPlayer_.Seek(whale_.GetTime());
	} else {
		soundPlayer_.Update(whale_.GetTime());
	}
	soundEditor_.SetExternalTime(whale_.GetTime());
}

void WhaleShow::Draw(DCC* dcc, const Camera* camera) {
	sea_.Draw(dcc, camera);
	whale_.Draw(dcc, camera);
}

void WhaleShow::SaveConfig() {
	sea_.SaveData();
	whale_.SaveData();
	soundEditor_.SaveAll();
}

void WhaleShow::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("クジラを出す")) {
		StartWhale();
	}
	ImGui::SetItemTooltip("インタラクトしたときと同じ。再生中に押すと最初から");
	ImGui::SameLine();
	ImGui::Text("エリア: %s  /  %s", areaTrigger_->IsInside(AreaTriggerName::kWhale) ? "中" : "外",
		whale_.IsPlaying() ? "再生中" : "待機中");

	if (ImGui::CollapsingHeader("クジラ", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::PushID("Whale");
		whale_.DrawImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("海と飛沫")) {
		ImGui::PushID("Sea");
		sea_.DrawImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("音")) {
		ImGui::PushID("Sound");
		soundEditor_.DrawImGui();
		ImGui::PopID();
	}
#endif
}
