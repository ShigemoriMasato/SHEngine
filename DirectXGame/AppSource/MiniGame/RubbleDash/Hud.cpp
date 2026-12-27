#include "Hud.h"
#include <format>

namespace RubbleDash {

	namespace {
		constexpr float kScreenWidth = 1280.0f;
		constexpr float kScreenHeight = 720.0f;
		constexpr size_t kMaxRects = 64;
		constexpr size_t kMaxTexts = 16;

		const std::string kFontPath = "851Gkktt_005.ttf";
		constexpr int kFontSize = 128;
		constexpr float kFontWorldSize = kFontSize * 0.5f;	// 文字はフォントの半分の大きさで描かれる (FontBasic.VS.hlsl)
		constexpr float kBaseline = 0.82f;		// 文字の上端から基準線までの割合

		constexpr float kGaugeWidth = 384.0f;
		constexpr float kGaugeHeight = 26.0f;
		constexpr float kGaugeY = 44.0f;
		constexpr float kBossWarnDistance = 40.0f;

		const Vector4 kWhite = { 1.0f, 1.0f, 1.0f, 1.0f };
		const Vector4 kYellow = { 1.0f, 0.88f, 0.3f, 1.0f };
		const Vector4 kPanel = { 0.0f, 0.0f, 0.0f, 0.55f };
	}

	void Hud::Initialize(SHEngine::Engine* engine) {
		fontLoader_ = engine->GetFontLoader();
		const Mesh& plane = engine->GetModelManager()->GetModelData(SHEngine::TestModel::Plane)->meshes.front();

		camera_.SetProjectionMatrix(OrthographicDesc());
		camera_.MakeMatrix();

		rectBuffer_ = container_.Create(BufferType::SRV, sizeof(Rect), uint32_t(kMaxRects), BufferNum::MatchSwapChain, "HudRects");
		rectRenderer_ = std::make_unique<SHEngine::Renderer>(SHEngine::VertexType::Default, plane);
		rectRenderer_->SetVS("Game/RubbleDash/HudRect.VS.hlsl");
		rectRenderer_->SetPS("Game/RubbleDash/HudRect.PS.hlsl");
		rectRenderer_->SetVSBuffer(BufferType::SRV, 0, rectBuffer_);
		rectRenderer_->SetDepthStencil(SHEngine::PSO::DepthStencilID::UI);
		rects_.reserve(kMaxRects);

		texts_.clear();
		for (size_t i = 0; i < kMaxTexts; ++i) {
			auto& text = texts_.emplace_back(std::make_unique<SHEngine::Text>());
			text->Initialize(plane, kFontPath, kFontSize, "RubbleDashHud" + std::to_string(i));
		}
	}

	void Hud::Reset() {
		warnTime_ = 0.0f;
		gainTime_ = 0.0f;
	}

	void Hud::Update(float deltaTime, const Game& game, const Events& events, float speedScale) {
		rects_.clear();
		textCount_ = 0;

		time_ += deltaTime;
		warnTime_ -= deltaTime;
		gainTime_ -= deltaTime;
		if (events.gain > 0) {
			gain_ = events.gain;
			gainTime_ = 1.5f;
		}
		if (events.isDeflected || (events.isCrash && game.GetWalls().GetBoss().z < kBossWarnDistance)) {
			warnTime_ = 1.6f;
		}

		// 遊び方は説明しない。出すのは操作だけ
		AddRect(12.0f, 576.0f, 250.0f, 132.0f, kPanel);
		AddText(L"動く : WASD / 左スティック", 22.0f, 584.0f, 17.0f, kWhite);
		AddText(L"撃つ : Space / A", 22.0f, 608.0f, 17.0f, kWhite);
		AddText(L"やり直し : R / Start", 22.0f, 632.0f, 17.0f, kWhite);
		AddText(L"戻る : Esc / Back", 22.0f, 656.0f, 17.0f, kWhite);
		AddText(std::format(L"速さ : J / K   {:.1f}倍", speedScale), 22.0f, 680.0f, 17.0f, kWhite);

		AddGauge(game);
		AddLesson(game);
		if (game.GetPhase() == Game::Phase::Clear && game.GetPhaseTime() > 2.5f) {
			AddMessage(L"R / Start でもう一度", 580.0f, 28.0f, kWhite);
			AddMessage(L"Esc / Back で戻る", 636.0f, 28.0f, kWhite);
		}

		if (!rects_.empty()) {
			rectBuffer_->CopyBuffer(rects_.data(), sizeof(Rect) * rects_.size());
		}
		rectRenderer_->instanceNum_ = uint32_t(rects_.size());
	}

	void Hud::AddGauge(const Game& game) {
		// チュートリアルでは、赤い壁へ突っ込む所から出す(先に出すと、何のゲージか分からない)
		const Tutorial::Step step = game.GetTutorial().GetStep();
		if (game.GetPhase() == Game::Phase::Clear || (game.GetPhase() == Game::Phase::Tutorial && step < Tutorial::Step::Charge)) {
			return;
		}

		// 1マスが赤い壁の1層。金色が赤い線まで届けば貫ける
		const Tuning& tuning = game.GetTuning();
		const int mass = game.GetRubble().GetMass();
		const int need = game.GetNeedMass();
		const float x = (kScreenWidth - kGaugeWidth) * 0.5f;
		const float goal = float(need) / tuning.fullMass;
		const float have = std::min(float(mass) / tuning.fullMass, goal);
		const bool isPierced = game.GetWalls().IsPierced();
		const bool isEnough = mass >= need;
		const float blink = 0.5f + 0.5f * std::sin(time_ * 14.0f);

		Vector4 frame = kWhite;
		if (warnTime_ > 0.0f) {
			frame = { 1.0f, 0.15f + 0.6f * blink, 0.1f + 0.6f * blink, 1.0f };
		} else if (isEnough) {
			frame = { 1.0f, 0.8f + 0.2f * blink, 0.4f + 0.6f * blink, 1.0f };
		}
		AddRect(x - 4.0f, kGaugeY - 4.0f, kGaugeWidth + 8.0f, kGaugeHeight + 8.0f, frame);
		AddRect(x, kGaugeY, kGaugeWidth, kGaugeHeight, { 0.07f, 0.07f, 0.09f, 1.0f });
		AddRect(x, kGaugeY, kGaugeWidth * goal, kGaugeHeight, { 0.42f, 0.08f, 0.08f, 1.0f });	// 残っている赤い壁
		AddRect(x, kGaugeY, kGaugeWidth * have, kGaugeHeight,
			isEnough ? Vector4{ 1.0f, 0.75f + 0.2f * blink, 0.25f + 0.4f * blink, 1.0f } : Vector4{ 1.0f, 0.6f, 0.15f, 1.0f });
		for (int i = 1; i < tuning.bossLayers; ++i) {
			AddRect(x + kGaugeWidth * float(i) / float(tuning.bossLayers) - 1.0f, kGaugeY, 2.0f, kGaugeHeight, { 0.0f, 0.0f, 0.0f, 0.6f });
		}
		if (!isPierced) {
			AddRect(x + kGaugeWidth * goal - 3.0f, kGaugeY - 10.0f, 6.0f, kGaugeHeight + 20.0f, { 1.0f, 0.15f, 0.12f, 1.0f });
		}

		const Vector4& color = isEnough ? kYellow : kWhite;
		if (isPierced) {
			AddCenterText(L"貫通！", kGaugeY + kGaugeHeight + 10.0f, 22.0f, color);
			return;
		}
		AddCenterText(isEnough ? L"赤い壁を貫ける！" : L"赤い壁を貫くのに必要な量", kGaugeY - 32.0f, 18.0f, color);
		const std::wstring amount = std::format(L"瓦礫 {} / {}", mass, need);
		AddCenterText(amount, kGaugeY + kGaugeHeight + 10.0f, 22.0f, color);
		if (gainTime_ > 0.0f) {
			AddText(std::format(L"+{}", gain_), kScreenWidth * 0.5f + MeasureText(amount, 22.0f) * 0.5f + 14.0f, kGaugeY + kGaugeHeight + 6.0f, 28.0f, kYellow);
		}
	}

	void Hud::AddLesson(const Game& game) {
		if (game.GetPhase() == Game::Phase::Play && game.GetPhaseTime() < 3.5f && game.GetCrashCount() == 0) {
			AddMessage(L"瓦礫を集めて、赤い壁を貫け！", 150.0f, 34.0f, kYellow);
			return;
		}
		const Tutorial::Step step = game.GetTutorial().GetStep();
		if (game.GetPhase() != Game::Phase::Tutorial || step == Tutorial::Step::Flung) {
			return;
		}

		// この場面では、同じ所にゲージが出る
		if (step != Tutorial::Step::Charge) {
			AddCenterText(L"チュートリアル", 16.0f, 20.0f, kWhite);
		}
		const std::wstring skip = L"Enter / Y でとばす";
		const float skipWidth = MeasureText(skip, 20.0f);
		AddRect(kScreenWidth - skipWidth - 40.0f, kScreenHeight - 56.0f, skipWidth + 24.0f, 38.0f, kPanel);
		AddText(skip, kScreenWidth - skipWidth - 28.0f, kScreenHeight - 50.0f, 20.0f, kWhite);

		// 案内は1度に1つだけ、やることを出す
		constexpr float kMessageY = 86.0f;
		const Tuning& tuning = game.GetTuning();
		const Vector4& blink = std::fmod(time_, 0.5f) < 0.3f ? kYellow : kWhite;
		if (step == Tutorial::Step::Collect) {
			AddMessage(std::format(L"動いて、金色の瓦礫を集めよう  {} / {}", game.GetRubble().GetMass(), tuning.lessonMass), kMessageY, 30.0f, kWhite);
		} else if (step == Tutorial::Step::Shoot) {
			const Wall& wall = game.GetWalls().GetAll().front();
			const Vector3& player = game.GetPlayer().GetPosition();
			const bool isBroken = std::any_of(wall.cells.begin(), wall.cells.end(), [](Cell cell) { return cell != Cell::Solid; });
			if (!isBroken) {
				AddMessage(L"Space / A で壁を撃て！", kMessageY, 34.0f, blink);
			} else if (!wall.IsOpen({ player.x, player.y }, tuning.bodyRadius)) {
				AddMessage(L"開いた穴へ飛び込もう", kMessageY, 30.0f, blink);
			}
		}
	}

	void Hud::AddRect(float x, float y, float width, float height, const Vector4& color) {
		if (rects_.size() < kMaxRects && width > 0.0f) {
			rects_.push_back({ { x, y }, { width, height }, color });
		}
	}

	float Hud::MeasureText(const std::wstring& text, float size) const {
		float length = 0.0f;
		for (wchar_t character : text) {
			length += fontLoader_->GetCharPosition(kFontPath, character, kFontSize).advanceX;
		}
		return length * size / kFontWorldSize;
	}

	void Hud::AddText(const std::wstring& text, float x, float y, float size, const Vector4& color) {
		if (textCount_ >= texts_.size()) {
			return;
		}
		SHEngine::Text& target = *texts_[textCount_++];
		const float scale = size / kFontWorldSize;
		Transform transform;
		// 左上原点の画面なので、上下を返す
		transform.scale = { scale, -scale, 1.0f };
		transform.position = { x, y + size * kBaseline, 0.0f };
		target.SetText(text);
		target.SetTransform(transform);
		target.SetColor(color);
		target.Update(camera_.GetVPMatrix());
	}

	void Hud::AddCenterText(const std::wstring& text, float y, float size, const Vector4& color) {
		AddText(text, (kScreenWidth - MeasureText(text, size)) * 0.5f, y, size, color);
	}

	void Hud::AddMessage(const std::wstring& text, float y, float size, const Vector4& color) {
		const float width = MeasureText(text, size);
		const float x = (kScreenWidth - width) * 0.5f;
		AddRect(x - 18.0f, y - 6.0f, width + 36.0f, size * 1.25f + 12.0f, kPanel);
		AddText(text, x, y, size, color);
	}

	void Hud::Draw(DCC* dcc) {
		if (rectRenderer_->instanceNum_ > 0) {
			rectRenderer_->Draw(dcc);
		}
		for (size_t i = 0; i < textCount_; ++i) {
			texts_[i]->Draw(dcc);
		}
	}
}
