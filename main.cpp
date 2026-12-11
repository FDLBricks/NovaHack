#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <deque>
#include <chrono>
#include <ctime>

using namespace geode::prelude;

static bool on(char const* id) { return Mod::get()->getSavedValue<bool>(id, false); }
static double num(char const* id, double def) { return Mod::get()->getSavedValue<double>(id, def); }

struct Item {
    int tab; char const* id; char const* name;
    bool slider = false; double def = 0, min = 0, max = 0, step = 0;
};
static char const* TABS[] = {"Player", "Level", "Visual", "HUD", "Style"};
static Item const ITEMS[] = {
    {0,"noclip","Noclip"}, {0,"noclip-p1","Noclip P1 Only"}, {0,"noclip-flash","Noclip Death Flash"},
    {0,"instant","Instant Respawn"}, {0,"hitboxes","Show Hitboxes"},
    {0,"speed","Speedhack",true,1,0.1,5,0.1}, {0,"speed-audio","Speed Affects Audio"},
    {1,"practice","Start In Practice"}, {1,"no-newbest","No New Best Popup"},
    {1,"no-shake","No Camera Shake"}, {1,"no-mirror","No Mirror Portal"}, {1,"unlock","Unlock Icons/Colors"},
    {2,"no-death","No Death Effect"}, {2,"no-spawn","No Spawn Effect"}, {2,"hide-player","Hide Player"},
    {2,"no-wave","No Wave Trail"}, {2,"solid-wave","Solid Wave Trail"},
    {2,"wave-size","Wave Trail Size",true,1,0.1,3,0.1}, {2,"hide-attempts","Hide Attempt Text"},
    {3,"h-fps","FPS"}, {3,"h-cps","CPS"}, {3,"h-att","Attempts"}, {3,"h-acc","Noclip Accuracy"},
    {3,"h-clock","Clock"}, {3,"h-cheat","Cheat Indicator"}, {3,"decimals","Decimal Percentage"},
    {4,"theme","Menu Theme (1-6)",true,1,1,6,1}, {4,"scale","Menu Scale",true,1,0.6,1.2,0.1},
    {4,"hud-scale","HUD Scale",true,0.4,0.2,0.8,0.05}, {4,"hud-alpha","HUD Opacity",true,180,50,255,25},
    {4,"hud-corner","HUD Corner (1-4)",true,1,1,4,1},
};

class Menu : public Popup {
    CCNode* m_page = nullptr;
    int m_tab = 0, m_index = 0;

    bool init() override {
        if (!Popup::init(420.f, 270.f)) return false;
        this->setTitle("NovaHack");
        this->rebuild();
        return true;
    }

    CCMenuItemSpriteExtra* button(char const* text, float scale, CCMenu* menu, CCPoint pos, std::function<void()> fn) {
        auto spr = ButtonSprite::create(text);
        spr->setScale(scale);
        auto btn = CCMenuItemExt::createSpriteExtra(spr, [fn](auto) {
            // deferred, so a rebuild never deletes the button mid-click
            queueInMainThread(fn);
        });
        btn->setPosition(pos);
        menu->addChild(btn);
        return btn;
    }

    void label(std::string const& text, CCPoint pos) {
        auto l = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        l->setAnchorPoint({0.f, 0.5f});
        l->setScale(0.4f);
        l->setPosition(pos);
        m_page->addChild(l);
    }

    void rebuild() {
        static ccColor3B const colors[] = {{255,255,255},{255,110,110},{120,255,150},{120,180,255},{200,130,255},{80,80,90}};
        m_bgSprite->setColor(colors[std::clamp((int)num("theme", 1) - 1, 0, 5)]);
        m_mainLayer->setScale(num("scale", 1));

        if (m_page) m_page->removeFromParent();
        m_page = CCNode::create();
        m_mainLayer->addChild(m_page);
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_page->addChild(menu);
        Ref<Menu> self = this;

        for (int i = 0; i < 5; i++) {
            auto b = button(TABS[i], 0.6f, menu, {55.f, 215.f - i * 36.f}, [self, i] {
                self->m_tab = i; self->m_index = 0; self->rebuild();
            });
            if (i != m_tab) b->setOpacity(120);
        }

        std::vector<Item const*> list;
        for (auto& it : ITEMS) if (it.tab == m_tab) list.push_back(&it);
        int pages = (list.size() + 5) / 6;

        for (int row = 0; row < 6 && m_index * 6 + row < (int)list.size(); row++) {
            auto it = list[m_index * 6 + row];
            float y = 220.f - row * 33.f;
            if (!it->slider) {
                auto t = CCMenuItemExt::createTogglerWithStandardSprites(0.65f, [it](CCMenuItemToggler* t) {
                    // isToggled() still holds the old state here
                    Mod::get()->setSavedValue<bool>(it->id, !t->isToggled());
                });
                t->toggle(on(it->id));
                t->setPosition({130.f, y});
                menu->addChild(t);
                label(it->name, {150.f, y});
            } else {
                double v = num(it->id, it->def);
                label(fmt::format("{}: {:.2f}", it->name, v), {115.f, y});
                for (int dir : {-1, 1}) {
                    button(dir < 0 ? "-" : "+", 0.5f, menu, {dir < 0 ? 340.f : 380.f, y}, [self, it, dir] {
                        double n = num(it->id, it->def) + dir * it->step;
                        Mod::get()->setSavedValue<double>(it->id, std::clamp(n, it->min, it->max));
                        self->rebuild();
                    });
                }
            }
        }
        if (pages > 1) button("Next Page", 0.5f, menu, {260.f, 22.f}, [self, pages] {
            self->m_index = (self->m_index + 1) % pages; self->rebuild();
        });
    }

public:
    static void open() {
        auto scene = CCDirector::get()->getRunningScene();
        if (scene->getChildByID("nova-menu")) return;
        auto pl = PlayLayer::get();
        if (pl && !pl->m_isPaused) pl->pauseGame(false);
        auto m = new Menu();
        if (m->init()) {
            m->autorelease();
            m->setID("nova-menu");
            m->show();
        } else delete m;
    }
};

$on_mod(Loaded) {
    listenForKeybindSettingPresses("menu-key", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) Menu::open();
    });
}

static bool cheating() {
    return on("noclip") || on("hitboxes") || std::abs(num("speed", 1) - 1) > 0.001;
}

class $modify(NovaPlay, PlayLayer) {
    struct Fields {
        CCLabelBMFont* hud = nullptr;
        std::deque<std::chrono::steady_clock::time_point> clicks;
        bool tainted = false, hit = false;
        int frames = 0, deadFrames = 0;
        float fps = 60.f;
    };

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        auto hud = CCLabelBMFont::create("", "bigFont.fnt");
        hud->setID("hud"_spr);
        this->addChild(hud, 1000);
        m_fields->hud = hud;
        if (on("practice")) this->togglePracticeMode(true);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->tainted = cheating();
        m_fields->frames = m_fields->deadFrames = 0;
    }

    // runs the original in test mode if this attempt used cheats
    template <class F> void safely(F fn) {
        bool old = m_isTestMode;
        if (m_fields->tainted || cheating()) m_isTestMode = true;
        fn();
        m_isTestMode = old;
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool anticheat = object && object == m_anticheatSpike;
        if (!anticheat && on("noclip") && (!on("noclip-p1") || player == m_player1)) {
            m_fields->tainted = m_fields->hit = true;
            return;
        }
        safely([&] { PlayLayer::destroyPlayer(player, object); });
        if (!anticheat && on("instant") && player->m_isDead) {
            Ref<PlayLayer> self = this;
            queueInMainThread([self] { if (PlayLayer::get() == self) self->resetLevel(); });
        }
    }

    void levelComplete() { safely([&] { PlayLayer::levelComplete(); }); }

    void showNewBest(bool a, int b, int c, bool d, bool e, bool f) {
        if (!on("no-newbest") && !m_fields->tainted) PlayLayer::showNewBest(a, b, c, d, e, f);
    }

    void updateProgressbar() {
        PlayLayer::updateProgressbar();
        if (on("decimals") && m_percentageLabel)
            m_percentageLabel->setString(fmt::format("{:.2f}%", this->getCurrentPercent()).c_str());
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto f = m_fields.self();
        if (cheating()) f->tainted = true;
        f->frames++;
        if (f->hit) f->deadFrames++;

        if (on("hide-player")) {
            m_player1->setVisible(false);
            if (m_player2) m_player2->setVisible(false);
        }
        if (on("hide-attempts") && m_attemptLabel) m_attemptLabel->setVisible(false);
        if (on("hitboxes") && m_debugDrawNode) {
            m_isDebugDrawEnabled = true;
            m_debugDrawNode->setVisible(true);
            this->updateDebugDraw();
        }

        float real = CCDirector::get()->getDeltaTime() / std::max(0.1, num("speed", 1));
        if (real > 0) f->fps += (1.f / real - f->fps) * 0.05f;
        auto now = std::chrono::steady_clock::now();
        while (!f->clicks.empty() && now - f->clicks.front() > std::chrono::seconds(1)) f->clicks.pop_front();

        if (!f->hud) return;
        std::string s;
        if (on("h-cheat")) s += f->tainted ? "CHEATING (not saved)\n" : "LEGIT\n";
        if (on("h-fps")) s += fmt::format("FPS: {:.0f}\n", f->fps);
        if (on("h-cps")) s += fmt::format("CPS: {}\n", f->clicks.size());
        if (on("h-att")) s += fmt::format("Attempt: {}\n", m_attempts);
        if (on("h-acc")) s += fmt::format("Accuracy: {:.2f}%\n", 100.0 * (f->frames - f->deadFrames) / f->frames);
        if (on("h-clock")) {
            auto t = std::time(nullptr);
            char buf[16];
            std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&t));
            s += buf;
        }
        auto win = CCDirector::get()->getWinSize();
        int c = (int)num("hud-corner", 1) - 1;
        bool right = c % 2, bottom = c >= 2;
        f->hud->setString(s.c_str());
        f->hud->setScale(num("hud-scale", 0.4));
        f->hud->setOpacity(num("hud-alpha", 180));
        f->hud->setColor(f->hit && on("noclip-flash") ? ccColor3B{255, 60, 60} : ccColor3B{255, 255, 255});
        f->hud->setAnchorPoint({right ? 1.f : 0.f, bottom ? 0.f : 1.f});
        f->hud->setPosition({right ? win.width - 4 : 4, bottom ? 4 : win.height - 4});
        f->hit = false;
    }
};

class $modify(GJBaseGameLayer) {
    void handleButton(bool down, int button, bool p1) {
        GJBaseGameLayer::handleButton(down, button, p1);
        auto pl = PlayLayer::get();
        if (down && pl && static_cast<GJBaseGameLayer*>(pl) == this)
            static_cast<NovaPlay*>(pl)->m_fields->clicks.push_back(std::chrono::steady_clock::now());
    }
    void shakeCamera(float a, float b, float c) {
        if (!on("no-shake")) GJBaseGameLayer::shakeCamera(a, b, c);
    }
    void toggleFlipped(bool flip, bool instant) {
        if (!on("no-mirror")) GJBaseGameLayer::toggleFlipped(flip, instant);
    }
};

class $modify(PlayerObject) {
    void playDeathEffect() { if (!on("no-death")) PlayerObject::playDeathEffect(); }
    void playSpawnEffect() { if (!on("no-spawn")) PlayerObject::playSpawnEffect(); }
};

class $modify(HardStreak) {
    void updateStroke(float dt) {
        if (on("no-wave")) return this->clear();
        if (on("solid-wave")) m_isSolid = true;
        float old = m_waveSize;
        m_waveSize *= num("wave-size", 1);
        HardStreak::updateStroke(dt);
        m_waveSize = old;
    }
};

class $modify(CCScheduler) {
    void update(float dt) {
        float speed = num("speed", 1);
        FMOD::ChannelGroup* group = nullptr;
        auto system = FMODAudioEngine::sharedEngine()->m_system;
        if (system && system->getMasterChannelGroup(&group) == FMOD_OK && group)
            group->setPitch(on("speed-audio") ? speed : 1.f);
        CCScheduler::update(dt * speed);
    }
};

class $modify(GameManager) {
    bool isIconUnlocked(int id, IconType type) { return on("unlock") || GameManager::isIconUnlocked(id, type); }
    bool isColorUnlocked(int id, UnlockType type) { return on("unlock") || GameManager::isColorUnlocked(id, type); }
};

static void addButton(CCNode* layer, char const* menuID) {
    auto menu = layer->getChildByID(menuID);
    if (!menu) return;
    auto spr = ButtonSprite::create("Nova");
    spr->setScale(0.6f);
    menu->addChild(CCMenuItemExt::createSpriteExtra(spr, [](auto) { Menu::open(); }));
    menu->updateLayout();
}

class $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        addButton(this, "bottom-menu");
        return true;
    }
};

class $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        addButton(this, "right-button-menu");
    }
};
