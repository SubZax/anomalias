#pragma once

#include <Geode/Geode.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/ui/Label.hpp>

#include <functional>
#include <vector>

#include "LevelGen.hpp"

// Pantalla que aparece con el nivel congelado: varias tarjetas con miniaturas de la
// misma zona, y solo una es la parte original.
class ChoiceLayer : public cocos2d::CCLayer {
public:
    static constexpr int ORIGINAL = -1;  // tarjeta con la zona de verdad
    static constexpr int TIMEOUT = -2;   // se acabó el tiempo

    struct Config {
        anomalias::Zone const* zone = nullptr;
        std::vector<int> cards;   // ORIGINAL o el índice de una versión falsa
        int number = 1;
        int total = 7;
        int streak = 0;
        float seconds = 10.f;
        bool scanner = true;      // ¿queda el escáner de este intento?
    };

    // onPick(tarjeta elegida, fracción de tiempo restante): se llama al decidir.
    // onDone(): se llama cuando hay que devolver el control al jugador.
    // onScan(): se llama al gastar el escáner.
    static ChoiceLayer* create(
        Config config, std::function<void(int, float)> onPick,
        std::function<void()> onDone, std::function<void()> onScan
    );

protected:
    enum class Phase { Choosing, Reveal, Countdown, Done };

    struct Card {
        int value;
        cocos2d::CCNode* node;
        cocos2d::CCLayerColor* border;
        geode::Label* label;
        cocos2d::CCSize size;
        bool discarded = false;
    };

    Config m_config;
    std::function<void(int, float)> m_onPick;
    std::function<void()> m_onDone;
    std::function<void()> m_onScan;
    std::vector<Card> m_cards;
    std::vector<cocos2d::CCLayerColor*> m_glitches;
    cocos2d::CCLayerColor* m_dim = nullptr;
    cocos2d::CCLayerColor* m_timerBar = nullptr;
    cocos2d::CCNode* m_scanButton = nullptr;
    geode::Label* m_title = nullptr;
    geode::Label* m_subtitle = nullptr;
    geode::Label* m_count = nullptr;
    geode::ListenerHandle m_keyListener;
    Phase m_phase = Phase::Choosing;
    float m_timeLeft = 0.f;
    float m_phaseTime = 0.f;
    float m_glitchTime = 0.f;
    float m_timerWidth = 0.f;
    int m_lastCount = 0;
    bool m_correct = false;

    bool init(Config config);
    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void update(float dt) override;

    Card makeCard(int value, int number, cocos2d::CCSize size);
    cocos2d::CCNode* makePreview(int value, cocos2d::CCSize size);
    void addObjects(cocos2d::CCNode* parent, std::vector<anomalias::PreviewObj> const& objs, int limit);
    void setBorder(Card& card, cocos2d::ccColor3B color);
    void pick(int cardIndex);
    void scan();
    void startCountdown();
    void updateGlitches(float dt);
    int cardAt(cocos2d::CCPoint world) const;
    static bool hit(cocos2d::CCNode* node, cocos2d::CCPoint world);
};
