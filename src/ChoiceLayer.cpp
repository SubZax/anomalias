#include "ChoiceLayer.hpp"

#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/ObjectToolbox.hpp>
#include <Geode/utils/random.hpp>

#include <algorithm>

using namespace geode::prelude;
using namespace anomalias;

namespace {
    constexpr float VIEW_WIDTH = 340.f;    // unidades del nivel que se ven en una tarjeta
    constexpr float REVEAL_OK = 0.9f;
    constexpr float REVEAL_FAIL = 1.7f;
    constexpr float COUNT_STEP = 0.4f;     // cada número de la cuenta atrás

    ccColor3B const RED = { 255, 70, 70 };
    ccColor3B const GREEN = { 80, 255, 110 };
    ccColor3B const GOLD = { 255, 215, 80 };
    ccColor3B const IDLE = { 25, 25, 40 };
    ccColor3B const HOVER = { 235, 235, 255 };

    void playSound(char const* file) {
        FMODAudioEngine::sharedEngine()->playEffect(file);
    }
}

ChoiceLayer* ChoiceLayer::create(
    Config config, std::function<void(int, float)> onPick,
    std::function<void()> onDone, std::function<void()> onScan
) {
    auto ret = new ChoiceLayer();
    ret->m_onPick = std::move(onPick);
    ret->m_onDone = std::move(onDone);
    ret->m_onScan = std::move(onScan);
    if (ret->init(std::move(config))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool ChoiceLayer::init(Config config) {
    if (!CCLayer::init()) return false;
    m_config = std::move(config);
    m_timeLeft = m_config.seconds;
    this->setID("choice-layer"_spr);

    auto win = CCDirector::get()->getWinSize();

    m_dim = CCLayerColor::create({ 8, 4, 20, 190 });
    this->addChild(m_dim, 0);

    for (int i = 0; i < 7; i++) {
        auto line = CCLayerColor::create({ 255, 0, 80, 70 }, win.width, 2.f);
        this->addChild(line, 1);
        m_glitches.push_back(line);
    }

    m_title = Label::create(
        fmt::format("ANOMALIA {}/{}", m_config.number, m_config.total), "bigFont.fnt"
    );
    m_title->setScale(0.7f);
    m_title->setColor(RED);
    m_title->setPosition({ win.width / 2, win.height - 26.f });
    this->addChild(m_title, 5);

    m_subtitle = Label::create("Esta zona está corrupta. ¿Cuál es la parte original?", "chatFont.fnt");
    m_subtitle->setScale(0.8f);
    m_subtitle->setPosition({ win.width / 2, win.height - 50.f });
    this->addChild(m_subtitle, 5);

    // Tarjetas
    int count = static_cast<int>(m_config.cards.size());
    float gap = 12.f;
    float width = std::min(170.f, (win.width - 40.f - gap * (count - 1)) / count);
    CCSize size { width, std::min(width * 0.82f, win.height - 150.f) };
    float total = width * count + gap * (count - 1);
    for (int i = 0; i < count; i++) {
        auto card = this->makeCard(m_config.cards[i], i + 1, size);
        card.node->setPosition({
            win.width / 2 - total / 2 + width / 2 + i * (width + gap), win.height / 2 - 2.f
        });
        this->addChild(card.node, 5);
        m_cards.push_back(card);
    }

    // Barra de tiempo
    m_timerWidth = std::min(total, win.width - 60.f);
    auto barBg = CCLayerColor::create({ 0, 0, 0, 160 }, m_timerWidth + 4.f, 10.f);
    barBg->setPosition({ win.width / 2 - m_timerWidth / 2 - 2.f, 42.f });
    this->addChild(barBg, 4);
    m_timerBar = CCLayerColor::create({ 80, 255, 110, 255 }, m_timerWidth, 6.f);
    m_timerBar->setPosition({ win.width / 2 - m_timerWidth / 2, 44.f });
    this->addChild(m_timerBar, 5);

    // Escáner: descarta una falsa, una vez por intento
    if (m_config.scanner && count > 2) {
        m_scanButton = CCNode::create();
        m_scanButton->setContentSize({ 130.f, 22.f });
        m_scanButton->setAnchorPoint({ 0.5f, 0.5f });
        m_scanButton->setPosition({ win.width / 2, 22.f });
        auto bg = CCLayerColor::create({ 40, 90, 200, 200 }, 130.f, 22.f);
        m_scanButton->addChild(bg);
        auto text = Label::create("ESCANER [Q]", "bigFont.fnt");
        text->setScale(0.35f);
        text->setPosition({ 65.f, 11.f });
        m_scanButton->addChild(text, 1);
        this->addChild(m_scanButton, 5);
    }

    if (m_config.streak > 1) {
        auto streak = Label::create(fmt::format("RACHA x{}", m_config.streak), "goldFont.fnt");
        streak->setScale(0.5f);
        streak->setAnchorPoint({ 1.f, 0.5f });
        streak->setPosition({ win.width - 12.f, 22.f });
        this->addChild(streak, 5);
    }

    m_count = Label::create("3", "bigFont.fnt");
    m_count->setScale(1.8f);
    m_count->setPosition({ win.width / 2, win.height / 2 + 40.f });
    m_count->setVisible(false);
    this->addChild(m_count, 10);

    this->setTouchEnabled(true);
    m_keyListener = KeyboardInputEvent().listen([this](KeyboardInputData& data) {
        if (m_phase != Phase::Choosing || !this->isVisible()) return ListenerResult::Propagate;
        int key = static_cast<int>(data.key);
        int index = -1;
        if (key >= KEY_One && key < KEY_One + 9) index = key - KEY_One;
        else if (key >= KEY_NumPad1 && key < KEY_NumPad1 + 9) index = key - KEY_NumPad1;
        else if (key != KEY_Q) return ListenerResult::Propagate;

        if (data.action == KeyboardInputData::Action::Press) {
            if (index < 0) this->scan();
            else if (index < static_cast<int>(m_cards.size())) this->pick(index);
        }
        return ListenerResult::Stop;
    });
    this->scheduleUpdate();
    playSound("unlockPath.ogg");
    return true;
}

ChoiceLayer::Card ChoiceLayer::makeCard(int value, int number, CCSize size) {
    Card card;
    card.value = value;
    card.size = size;

    card.node = CCNode::create();
    card.node->setContentSize(size);
    card.node->setAnchorPoint({ 0.5f, 0.5f });

    card.border = CCLayerColor::create({ IDLE.r, IDLE.g, IDLE.b, 255 }, size.width + 6.f, size.height + 6.f);
    card.border->setPosition({ -3.f, -3.f });
    card.node->addChild(card.border, 0);

    card.node->addChild(this->makePreview(value, size), 1);

    card.label = Label::create(std::to_string(number), "goldFont.fnt");
    card.label->setScale(0.7f);
    card.label->setPosition({ size.width / 2, -16.f });
    card.node->addChild(card.label, 2);
    return card;
}

CCNode* ChoiceLayer::makePreview(int value, CCSize size) {
    auto stencil = CCLayerColor::create({ 255, 255, 255, 255 }, size.width, size.height);
    auto clip = CCClippingNode::create(stencil);
    clip->setContentSize(size);
    clip->addChild(CCLayerColor::create({ 48, 82, 190, 255 }, size.width, size.height));

    auto const& zone = *m_config.zone;
    float scale = size.width / VIEW_WIDTH;

    auto world = CCNode::create();
    world->setScale(scale);
    // El centro de la zona cae en el centro de la tarjeta.
    world->setPosition({
        size.width / 2 - zone.midX() * scale,
        size.height / 2 - zone.focusY * scale
    });
    clip->addChild(world, 1);

    // Suelo, si entra en la vista
    auto ground = CCLayerColor::create({ 20, 40, 120, 255 }, VIEW_WIDTH, 200.f);
    ground->setPosition({ zone.midX() - VIEW_WIDTH / 2, -200.f });
    world->addChild(ground, -2);

    this->addObjects(world, zone.common, 260);
    this->addObjects(
        world, value == ORIGINAL ? zone.original.preview : zone.fakes[value].preview, 200
    );
    return clip;
}

void ChoiceLayer::addObjects(CCNode* parent, std::vector<PreviewObj> const& objs, int limit) {
    auto toolbox = ObjectToolbox::sharedState();
    auto cache = CCSpriteFrameCache::get();
    int added = 0;
    // Primero lo importante, por si se llega al límite.
    for (int pass = 0; pass < 2; pass++) {
        for (auto const& o : objs) {
            bool deco = o.kind == Kind::Deco;
            if (deco != (pass == 1)) continue;
            if (added >= limit) return;
            char const* name = toolbox->intKeyToFrame(o.id);
            if (!name || std::string_view(name).starts_with("edit_")) continue;
            auto frame = cache->spriteFrameByName(name);
            if (!frame) continue;
            auto sprite = CCSprite::createWithSpriteFrame(frame);
            if (!sprite) continue;
            sprite->setPosition({ o.x, o.y });
            sprite->setRotation(o.rot);
            sprite->setScaleX(o.scaleX);
            sprite->setScaleY(o.scaleY);
            sprite->setFlipX(o.flipX);
            sprite->setFlipY(o.flipY);
            if (deco) {
                sprite->setOpacity(45);
                sprite->setColor({ 150, 180, 255 });
            }
            int z = deco ? -1 : (o.kind == Kind::Solid ? 0 : (o.kind == Kind::Portal ? 1 : 2));
            parent->addChild(sprite, z);
            added++;
        }
    }
}

void ChoiceLayer::registerWithTouchDispatcher() {
    CCTouchDispatcher::get()->addTargetedDelegate(this, -700, true);
}

bool ChoiceLayer::hit(CCNode* node, CCPoint world) {
    auto p = node->convertToNodeSpace(world);
    auto s = node->getContentSize();
    return p.x >= 0.f && p.y >= 0.f && p.x <= s.width && p.y <= s.height;
}

int ChoiceLayer::cardAt(CCPoint world) const {
    for (size_t i = 0; i < m_cards.size(); i++) {
        if (!m_cards[i].discarded && hit(m_cards[i].node, world)) return static_cast<int>(i);
    }
    return -1;
}

bool ChoiceLayer::ccTouchBegan(CCTouch* touch, CCEvent*) {
    if (!this->isVisible()) return false;  // hay un menú de pausa encima
    if (m_phase == Phase::Countdown || m_phase == Phase::Done) return false;  // el clic ya es del jugador
    if (m_phase == Phase::Choosing) {
        auto pos = touch->getLocation();
        if (m_scanButton && m_scanButton->isVisible() && hit(m_scanButton, pos)) this->scan();
        else if (int index = this->cardAt(pos); index >= 0) this->pick(index);
    }
    return true;
}

void ChoiceLayer::setBorder(Card& card, ccColor3B color) {
    card.border->setColor(color);
}

void ChoiceLayer::scan() {
    if (m_phase != Phase::Choosing || !m_scanButton || !m_scanButton->isVisible()) return;
    m_scanButton->setVisible(false);
    std::vector<size_t> fakes;
    for (size_t i = 0; i < m_cards.size(); i++) {
        if (m_cards[i].value != ORIGINAL && !m_cards[i].discarded) fakes.push_back(i);
    }
    if (fakes.empty()) return;
    auto& card = m_cards[fakes[geode::utils::random::generate<size_t>(0, fakes.size())]];
    card.discarded = true;
    this->setBorder(card, { 90, 20, 20 });
    card.label->setText("FALSA");
    card.label->setScale(0.5f);
    auto cover = CCLayerColor::create({ 10, 0, 0, 205 }, card.size.width, card.size.height);
    card.node->addChild(cover, 3);
    playSound("counter003.ogg");
    m_onScan();
}

void ChoiceLayer::pick(int index) {
    if (m_phase != Phase::Choosing) return;
    if (index >= 0 && m_cards[index].discarded) return;

    int value = index >= 0 ? m_cards[index].value : TIMEOUT;
    m_correct = value == ORIGINAL;
    m_phase = Phase::Reveal;
    m_phaseTime = 0.f;
    if (m_scanButton) m_scanButton->setVisible(false);

    for (size_t i = 0; i < m_cards.size(); i++) {
        auto& card = m_cards[i];
        card.node->setScale(1.f);
        if (card.value == ORIGINAL) {
            this->setBorder(card, GREEN);
            card.label->setText("ORIGINAL");
            card.label->setScale(0.55f);
        }
        else if (static_cast<int>(i) == index) this->setBorder(card, RED);
        else if (!card.discarded) this->setBorder(card, IDLE);
    }

    float left = std::clamp(m_timeLeft / m_config.seconds, 0.f, 1.f);
    if (m_correct) {
        m_title->setText(left > 0.7f ? "PERFECTO!" : "RESTAURADO!");
        m_title->setColor(left > 0.7f ? GOLD : GREEN);
        m_subtitle->setText("La zona ha vuelto a su estado original");
        playSound("gold02.ogg");
        for (auto line : m_glitches) line->setVisible(false);
    }
    else {
        m_title->setText(value == TIMEOUT ? "SIN TIEMPO!" : "INCORRECTO!");
        m_subtitle->setText("Fíjate bien en la original para la próxima...");
        playSound("explode_11.ogg");
    }
    m_onPick(value, left);
}

void ChoiceLayer::startCountdown() {
    m_phase = Phase::Countdown;
    m_phaseTime = 0.f;
    m_lastCount = 0;
    // Se quita todo para que se vea el nivel de verdad antes de seguir.
    for (auto& card : m_cards) card.node->setVisible(false);
    for (auto line : m_glitches) line->setVisible(false);
    m_dim->setOpacity(40);
    m_timerBar->setVisible(false);
    m_subtitle->setText("Prepárate");
    m_count->setVisible(true);
}

void ChoiceLayer::updateGlitches(float dt) {
    m_glitchTime += dt;
    if (m_glitchTime < 0.07f) return;
    m_glitchTime = 0.f;
    auto win = CCDirector::get()->getWinSize();
    auto rnd = [](float a, float b) { return geode::utils::random::generate<float>(a, b); };
    for (auto line : m_glitches) {
        line->setPosition({ rnd(-60.f, 60.f), rnd(0.f, win.height) });
        line->setContentSize({ win.width, rnd(1.f, 7.f) });
        bool red = rnd(0.f, 1.f) < 0.5f;
        line->setColor(red ? ccColor3B { 255, 0, 80 } : ccColor3B { 0, 220, 255 });
        line->setOpacity(static_cast<GLubyte>(rnd(15.f, 80.f)));
    }
    m_title->setPosition({ win.width / 2 + rnd(-2.f, 2.f), win.height - 26.f + rnd(-1.5f, 1.5f) });
}

void ChoiceLayer::update(float dt) {
    if (!this->isVisible()) return;
    Ref<ChoiceLayer> keep = this;  // onDone nos quita de la escena

    switch (m_phase) {
        case Phase::Choosing: {
            this->updateGlitches(dt);
            m_timeLeft -= dt;
            float left = std::clamp(m_timeLeft / m_config.seconds, 0.f, 1.f);
            m_timerBar->setContentSize({ m_timerWidth * left, 6.f });
            m_timerBar->setColor({
                static_cast<GLubyte>(255 - 175 * left), static_cast<GLubyte>(70 + 185 * left), 90
            });
            int hovered = this->cardAt(geode::cocos::getMousePos());
            for (size_t i = 0; i < m_cards.size(); i++) {
                auto& card = m_cards[i];
                if (card.discarded) continue;
                bool on = static_cast<int>(i) == hovered;
                card.node->setScale(on ? 1.05f : 1.f);
                this->setBorder(card, on ? HOVER : IDLE);
            }
            if (m_timeLeft <= 0.f) this->pick(-1);
            break;
        }
        case Phase::Reveal:
            m_phaseTime += dt;
            if (m_phaseTime >= (m_correct ? REVEAL_OK : REVEAL_FAIL)) this->startCountdown();
            break;
        case Phase::Countdown: {
            m_phaseTime += dt;
            int number = 3 - static_cast<int>(m_phaseTime / COUNT_STEP);
            if (number <= 0) {
                m_phase = Phase::Done;
                m_keyListener.destroy();
                m_onDone();
                return;
            }
            if (number != m_lastCount) {
                m_lastCount = number;
                m_count->setText(std::to_string(number));
                playSound("counter003.ogg");
            }
            break;
        }
        case Phase::Done:
            break;
    }
}
