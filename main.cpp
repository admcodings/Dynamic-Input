#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

static int g_ticks = 0;            // 0 = off, or 2 / 4 / 8 / 16
static bool g_usedThisRun = false; // blocks saving for buffered runs

struct Held { bool down = false; bool pending = false; int age = 0; };
static Held g_held[2];

// Holding only helps these modes. On ship, wave, robot and swing a
// longer hold would change your movement instead.
static bool canBuffer(PlayerObject* p) {
    return p && !p->m_isShip && !p->m_isDart && !p->m_isRobot && !p->m_isSwing;
}

class $modify(DynamicGame, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (button != 1 || !PlayLayer::get()) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }
        auto& h = g_held[isPlayer1 ? 0 : 1];
        if (down) {
            // finish a delayed release before the new click
            if (h.pending) GJBaseGameLayer::handleButton(false, button, isPlayer1);
            h = { true, false, 0 };
        } else {
            auto player = isPlayer1 ? m_player1 : m_player2;
            if (h.down && h.age < g_ticks && canBuffer(player)) {
                h.pending = true; // released early: keep holding
                return;
            }
            h = {};
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (!PlayLayer::get() || isHalfTick) return;
        if (g_ticks > 0) g_usedThisRun = true;
        for (int i = 0; i < 2; i++) {
            auto& h = g_held[i];
            if (!h.down) continue;
            h.age++;
            if (h.pending && h.age >= g_ticks) {
                h = {};
                GJBaseGameLayer::handleButton(false, 1, i == 0);
            }
        }
    }
};

class $modify(DynamicPlay, PlayLayer) {
    void resetLevel() {
        g_held[0] = {};
        g_held[1] = {};
        PlayLayer::resetLevel();
        g_usedThisRun = g_ticks > 0;
    }

    // Safe mode: treat buffered runs like test mode so nothing is saved
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool old = m_isTestMode;
        if (g_usedThisRun) m_isTestMode = true;
        PlayLayer::destroyPlayer(player, object);
        m_isTestMode = old;
    }

    void levelComplete() {
        bool old = m_isTestMode;
        if (g_usedThisRun) m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = old;
    }
};

class DynamicMenu : public geode::Popup {
    bool init() {
        if (!Popup::init(280.f, 130.f)) return false;
        this->setTitle("Dynamic");

        int const options[] = { 0, 2, 4, 8, 16 };
        for (int i = 0; i < 5; i++) {
            int value = options[i];
            auto label = value == 0 ? std::string("Off") : std::to_string(value);
            auto sprite = ButtonSprite::create(
                label.c_str(), 30, true, "bigFont.fnt",
                value == g_ticks ? "GJ_button_02.png" : "GJ_button_01.png",
                30.f, .7f
            );
            auto button = CCMenuItemExt::createSpriteExtra(sprite, [this, value](auto) {
                g_ticks = value;
                Mod::get()->setSavedValue<int>("ticks", value);
                if (value > 0) g_usedThisRun = true;
                this->onClose(nullptr);
            });
            button->setPosition({ 40.f + i * 50.f, 55.f });
            m_buttonMenu->addChild(button);
        }
        return true;
    }

public:
    static DynamicMenu* create() {
        auto ret = new DynamicMenu();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    void toggleClose() { this->onClose(nullptr); }
};

$on_mod(Loaded) {
    g_ticks = Mod::get()->getSavedValue<int>("ticks", 0);

    listenForKeybindSettingPresses("open-menu", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto scene = CCDirector::get()->getRunningScene();
        if (!scene) return;
        if (auto open = static_cast<DynamicMenu*>(scene->getChildByID("dynamic-menu"_spr))) {
            open->toggleClose();
            return;
        }
        if (auto play = PlayLayer::get()) {
            if (!play->m_isPaused) play->pauseGame(false);
        }
        auto menu = DynamicMenu::create();
        menu->setID("dynamic-menu"_spr);
        menu->show();
    });
}
