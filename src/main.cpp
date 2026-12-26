#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/GJEffectManager.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/PlatformToolbox.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/Notification.hpp>

#include <algorithm>
#include <random>
#include <utility>

#include "ChoiceLayer.hpp"
#include "LevelGen.hpp"

using namespace geode::prelude;
using namespace anomalias;

namespace {
    // Solo hay un PlayLayer a la vez, así que basta con apuntar cuál está congelado.
    PlayLayer* s_frozen = nullptr;
    // Con el modo seguro no se guarda progreso mientras se juega con anomalías.
    bool s_blockProgress = false;

    constexpr float GROUND_Y = 90.f;  // el juego suma 90 a la Y del texto del nivel

    enum class State { Pending, Solved, Failed };

    struct Run {
        int zone = 0;
        State state = State::Pending;
        int shown = ChoiceLayer::TIMEOUT;  // versión falsa elegida, si falló
        bool killed = false;
        CCNode* marker = nullptr;
    };

    int setting(char const* key) {
        return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
    }

    // Menos cambios por versión falsa = más difícil de distinguir.
    int changesPerFake() {
        auto mode = Mod::get()->getSettingValue<std::string>("subtlety");
        if (mode == "Facil") return 3;
        if (mode == "Dificil") return 1;
        return 2;
    }

    bool isMainLevel(GJGameLevel* level) {
        if (!level || level->m_levelType != GJLevelType::Main) return false;
        int id = level->m_levelID.value();
        return id >= 1 && id <= 22;  // de Stereo Madness a Dash
    }
}

class $modify(AnomPlayLayer, PlayLayer) {
    struct Fields {
        std::mt19937 rng { std::random_device {}() };
        std::vector<Zone> zones;
        std::vector<Run> runs;
        ChoiceLayer* overlay = nullptr;
        geode::Label* hud = nullptr;
        bool frozen = false;
        bool safe = true;
        bool built = false;
        bool scannerUsed = false;
        bool testModeForced = false;
        int solved = 0;
        int streak = 0;
        int score = 0;
        float speedSum = 0.f;

        ~Fields() {
            // Si el PlayLayer desaparece congelado, no hay que dejar el puntero colgando.
            if (frozen) s_frozen = nullptr;
        }
    };

    bool active() { return !m_fields->zones.empty(); }

    // ---------------------------------------------------------------- Carga

    void prepareCreateObjectsFromSetup(std::string& levelString) {
        s_frozen = nullptr;
        s_blockProgress = false;
        if (Mod::get()->getSettingValue<bool>("enabled") && isMainLevel(m_level)) {
            this->corruptLevel(levelString);
        }
        PlayLayer::prepareCreateObjectsFromSetup(levelString);
    }

    void corruptLevel(std::string& levelString) {
        // Normalmente llega ya descomprimido, pero se admite también comprimido.
        bool packed = levelString.find(';') == std::string::npos;
        std::string text = packed ? ZipUtils::decompressString(levelString, false, 0) : levelString;

        auto f = m_fields.self();
        GenOptions options;
        options.changes = changesPerFake();
        auto result = generate(text, options, f->rng);
        if (result.zones.empty()) {
            log::warn("No se pudieron crear anomalias en el nivel {}", m_level->m_levelID.value());
            return;
        }
        log::info(
            "Nivel {}: {} zonas preparadas", m_level->m_levelID.value(), result.zones.size()
        );
        f->zones = std::move(result.zones);
        f->safe = Mod::get()->getSettingValue<bool>("safe-mode");
        s_blockProgress = f->safe;
        levelString = packed ? std::string(ZipUtils::compressString(result.level, false, 6, 0)) : std::move(result.level);
    }

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        if (!this->active()) return;
        auto f = m_fields.self();
        f->built = true;

        auto win = CCDirector::get()->getWinSize();
        f->hud = Label::create("", "bigFont.fnt");
        f->hud->setScale(0.3f);
        f->hud->setAnchorPoint({ 0.f, 0.5f });
        f->hud->setPosition({ 6.f, win.height - 24.f });
        f->hud->setOpacity(150);
        f->hud->setID("hud"_spr);
        this->addChild(f->hud, 60);

        if (f->runs.empty()) this->newAttempt();
        this->applyAll();
    }

    // ---------------------------------------------------------------- Zonas

    void setGroup(int group, bool on) {
        if (m_effectManager->isGroupEnabled(group) != on) this->toggleGroup(group, on);
    }

    // Deja visible una sola versión de la zona.
    void applyZone(Zone const& zone, Run const* run) {
        bool original = !run || run->state == State::Solved;
        int fake = run && run->state == State::Failed ? run->shown : ChoiceLayer::TIMEOUT;
        this->setGroup(zone.original.group, original);
        this->setGroup(zone.corrupted.group, !original && fake < 0);
        for (int i = 0; i < static_cast<int>(zone.fakes.size()); i++) {
            this->setGroup(zone.fakes[i].group, !original && fake == i);
        }
    }

    void applyAll() {
        auto f = m_fields.self();
        for (int i = 0; i < static_cast<int>(f->zones.size()); i++) {
            Run const* run = nullptr;
            for (auto const& r : f->runs) if (r.zone == i) run = &r;
            this->applyZone(f->zones[i], run);
        }
        this->refreshMarkers();
        this->refreshHud();
    }

    // Reparte anomalías nuevas al azar por el nivel.
    void newAttempt() {
        auto f = m_fields.self();
        this->clearMarkers();
        f->runs.clear();
        for (int zone : pickZones(static_cast<int>(f->zones.size()), setting("anomalies"), f->rng)) {
            Run run;
            run.zone = zone;
            f->runs.push_back(run);
        }
        f->scannerUsed = false;
        f->solved = 0;
        f->streak = 0;
        f->score = 0;
        f->speedSum = 0.f;
    }

    void clearMarkers() {
        for (auto& run : m_fields->runs) {
            if (run.marker) run.marker->removeFromParent();
            run.marker = nullptr;
        }
    }

    // Un velo rojo con un "?" encima de cada zona corrupta.
    void refreshMarkers() {
        auto f = m_fields.self();
        if (!f->built || !m_objectLayer) return;
        for (auto& run : f->runs) {
            bool show = run.state == State::Pending;
            if (!show && run.marker) {
                run.marker->removeFromParent();
                run.marker = nullptr;
            }
            if (show && !run.marker) {
                auto const& zone = f->zones[run.zone];
                float width = zone.x1 - zone.x0;
                auto veil = CCLayerColor::create({ 255, 0, 60, 45 }, width, 260.f);
                veil->setPosition({
                    zone.x0, std::max(GROUND_Y, zone.focusY + GROUND_Y - 130.f)
                });
                veil->runAction(CCRepeatForever::create(CCSequence::create(
                    CCFadeTo::create(0.12f, 75), CCFadeTo::create(0.05f, 20),
                    CCFadeTo::create(0.2f, 55), nullptr
                )));
                auto mark = Label::create("?", "bigFont.fnt");
                mark->setColor({ 255, 90, 90 });
                mark->setPosition({ width / 2, 200.f });
                veil->addChild(mark);
                m_objectLayer->addChild(veil, 9999);
                run.marker = veil;
            }
        }
    }

    void refreshHud() {
        auto f = m_fields.self();
        if (!f->hud) return;
        f->hud->setText(fmt::format("ANOMALIAS {}/{}   {} PTS", f->solved, f->runs.size(), f->score));
    }

    // ---------------------------------------------------------------- Partida

    void resetLevel() {
        auto f = m_fields.self();
        if (f->frozen) this->unfreeze();
        if (f->testModeForced) {
            m_isTestMode = false;
            f->testModeForced = false;
        }
        PlayLayer::resetLevel();
        if (!this->active()) return;

        // En práctica, al volver a un checkpoint se conserva lo que ya se restauró.
        bool fromCheckpoint = m_isPracticeMode && !f->runs.empty() &&
            m_checkpointArray && m_checkpointArray->count() > 0;
        if (fromCheckpoint) {
            for (auto& run : f->runs) {
                if (run.state == State::Failed) run.state = State::Pending;
                run.killed = false;
            }
        }
        else this->newAttempt();
        this->applyAll();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!this->active()) return;
        auto f = m_fields.self();
        if (f->frozen || m_hasCompletedLevel || !m_player1 || m_player1->m_isDead) return;

        float x = m_player1->getPositionX();
        // Medio segundo de margen antes de la zona, según la velocidad del nivel.
        float lead = std::clamp(m_player1->m_playerSpeed * 360.f * 0.5f, 150.f, 300.f);

        for (size_t i = 0; i < f->runs.size(); i++) {
            auto& run = f->runs[i];
            auto const& zone = f->zones[run.zone];
            if (run.state == State::Failed) {
                // Si por suerte sobrevive a la versión falsa, el fallo cuenta igualmente.
                if (!run.killed && x >= zone.midX()) {
                    run.killed = true;
                    this->killPlayer(zone);
                    return;
                }
            }
            else if (run.state == State::Pending && x >= zone.x0 - lead) {
                if (x < zone.x0) {
                    this->beginChoice(i);
                    return;
                }
                // Ya está dentro (por ejemplo, un checkpoint puesto en mal sitio): se restaura sin más.
                run.state = State::Solved;
                this->applyAll();
            }
        }
    }

    void killPlayer(Zone const& zone) {
        // El muro de pinchos sirve como "culpable" de la muerte.
        GameObject* spike = nullptr;
        if (auto group = this->getGroup(zone.corrupted.group); group && group->count() > 0) {
            spike = static_cast<GameObject*>(group->objectAtIndex(0));
        }
        this->destroyPlayer(m_player1, spike);
    }

    void beginChoice(size_t index) {
        auto f = m_fields.self();
        auto const& zone = f->zones[f->runs[index].zone];

        std::vector<int> cards;
        for (int i = 0; i < static_cast<int>(zone.fakes.size()); i++) cards.push_back(i);
        std::shuffle(cards.begin(), cards.end(), f->rng);
        cards.resize(std::clamp<size_t>(setting("cards") - 1, 1, cards.size()));
        cards.push_back(ChoiceLayer::ORIGINAL);
        std::shuffle(cards.begin(), cards.end(), f->rng);

        ChoiceLayer::Config config;
        config.zone = &zone;
        config.cards = std::move(cards);
        config.number = static_cast<int>(index) + 1;
        config.total = static_cast<int>(f->runs.size());
        config.streak = f->streak;
        config.seconds = static_cast<float>(setting("time"));
        config.scanner = !f->scannerUsed;

        auto overlay = ChoiceLayer::create(
            std::move(config),
            [this, index](int value, float left) { this->onPicked(index, value, left); },
            [this] { this->unfreeze(); },
            [this] { m_fields->scannerUsed = true; }
        );
        if (!overlay) return;

        f->overlay = overlay;
        f->frozen = true;
        s_frozen = this;
        this->addChild(overlay, 500);
        FMODAudioEngine::sharedEngine()->pauseAllMusic(true);
        PlatformToolbox::showCursor();
    }

    void onPicked(size_t index, int value, float left) {
        auto f = m_fields.self();
        auto& run = f->runs[index];
        if (value == ChoiceLayer::ORIGINAL) {
            run.state = State::Solved;
            f->solved++;
            f->streak++;
            f->speedSum += left;
            // Acertar rápido y seguido da más puntos.
            f->score += static_cast<int>((100.f + 100.f * left) * std::min(f->streak, 5));
        }
        else {
            run.state = State::Failed;
            run.shown = value;
            f->streak = 0;
        }
        this->applyAll();
        // Con el nivel congelado hay que refrescar a mano lo que se ve.
        this->updateVisibility(0.f);
    }

    void unfreeze() {
        auto f = m_fields.self();
        if (!f->frozen) return;
        f->frozen = false;
        s_frozen = nullptr;
        if (auto overlay = std::exchange(f->overlay, nullptr)) overlay->removeFromParent();
        this->cleanInputs();
        FMODAudioEngine::sharedEngine()->resumeAllMusic();
        if (!GameManager::get()->getGameVariable("0024")) PlatformToolbox::hideCursor();
    }

    // Mientras estaba congelado se acumularon pulsaciones. De cada botón solo importa cómo
    // quedó al final: así la nave sigue subiendo si la mantienes, y nada salta por accidente.
    void cleanInputs() {
        std::vector<PlayerButtonCommand> last;
        for (auto const& cmd : m_queuedButtons) {
            std::erase_if(last, [&](PlayerButtonCommand const& other) {
                return other.m_button == cmd.m_button && other.m_isPlayer2 == cmd.m_isPlayer2;
            });
            last.push_back(cmd);
        }
        std::erase_if(last, [&](PlayerButtonCommand const& cmd) {
            auto player = cmd.m_isPlayer2 && m_player2 ? m_player2 : m_player1;
            auto it = player->m_holdingButtons.find(static_cast<int>(cmd.m_button));
            bool held = it != player->m_holdingButtons.end() && it->second;
            return held == cmd.m_isPush;
        });
        m_queuedButtons = last;
    }

    // ---------------------------------------------------------------- Pausa

    void pauseGame(bool unfocused) {
        PlayLayer::pauseGame(unfocused);
        auto f = m_fields.self();
        if (f->frozen && f->overlay && m_isPaused) f->overlay->setVisible(false);
    }

    void resume() {
        PlayLayer::resume();
        auto f = m_fields.self();
        if (!f->frozen || !f->overlay) return;
        f->overlay->setVisible(true);
        FMODAudioEngine::sharedEngine()->pauseAllMusic(true);
        PlatformToolbox::showCursor();
    }

    // ---------------------------------------------------------------- Final y modo seguro

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool guard = this->active() && m_fields->safe && !m_isTestMode;
        if (guard) m_isTestMode = true;
        PlayLayer::destroyPlayer(player, object);
        if (guard) m_isTestMode = false;
    }

    void levelComplete() {
        auto f = m_fields.self();
        if (this->active() && f->safe && !m_isTestMode) {
            m_isTestMode = true;
            f->testModeForced = true;  // se devuelve al reiniciar
        }
        PlayLayer::levelComplete();
        if (!this->active() || f->runs.empty()) return;

        float speed = f->speedSum / static_cast<float>(f->runs.size());
        char const* rank = speed > 0.7f && !f->scannerUsed ? "S" : speed > 0.55f ? "A" : speed > 0.35f ? "B" : "C";
        Notification::create(
            fmt::format("Rango {}  -  {}/{} anomalias  -  {} pts", rank, f->solved, f->runs.size(), f->score),
            NotificationIcon::Success, 4.f
        )->show();
    }

    void onQuit() {
        if (m_fields->frozen) this->unfreeze();
        PlayLayer::onQuit();
        s_frozen = nullptr;
        s_blockProgress = false;
    }
};

class $modify(GJBaseGameLayer) {
    void update(float dt) {
        // Nivel congelado: no avanza nada hasta que el jugador elija.
        if (s_frozen && static_cast<GJBaseGameLayer*>(s_frozen) == this) return;
        GJBaseGameLayer::update(dt);
    }
};

class $modify(GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChkValid) {
        if (s_blockProgress) return;
        GJGameLevel::savePercentage(percent, isPracticeMode, clicks, attempts, isChkValid);
    }
};
