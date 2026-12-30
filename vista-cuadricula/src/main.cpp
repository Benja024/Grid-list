#include <Geode/Geode.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>

#include "GridView.hpp"

using namespace geode::prelude;

namespace {
    constexpr int MIN_COLUMNS = 2;
    constexpr int MAX_COLUMNS = 10;

    int savedColumns() {
        return std::clamp<int>(
            static_cast<int>(Mod::get()->getSettingValue<int64_t>("columns")), MIN_COLUMNS, MAX_COLUMNS
        );
    }

    std::string lowercase(std::string text) {
        for (auto& c : text) {
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        }
        return text;
    }
}

class $modify(GridBrowserLayer, LevelBrowserLayer) {
    struct Fields {
        // Levels of the current page, exactly as the game delivered them.
        Ref<CCArray> m_pageItems;
        // Children of m_list. Kept alive here because the game may drop m_list.
        Ref<GridView> m_grid;
        Ref<CCMenu> m_controls;
        bool m_vanillaDisabled = false;
        // Vanilla nodes that make no sense in grid view, hidden by this mod.
        std::vector<Ref<CCNode>> m_hidden;
    };

    bool isLocal() {
        return m_searchObject && m_searchObject->m_searchType == SearchType::MyLevels;
    }

    // Online searches and the editor list remember their view separately.
    char const* modeKey() {
        return this->isLocal() ? "grid-local" : "grid-online";
    }

    bool gridEnabled() {
        return Mod::get()->getSavedValue<bool>(this->modeKey(), true);
    }

    // Only plain level lists get a grid. Level lists, smart templates, overlays
    // and the daily recall screen keep the vanilla view: their cells do more
    // than opening a level.
    bool supportsGrid() {
        if (m_isOverlay || !m_searchObject || !m_list || !m_list->m_listView) return false;
        if (typeinfo_cast<LevelListLayer*>(this)) return false;

        auto items = m_fields->m_pageItems.data();
        if (!items || items->count() == 0) return false;
        for (auto item : CCArrayExt<CCObject*>(items)) {
            auto level = typeinfo_cast<GJGameLevel*>(item);
            if (!level || level->m_recallDailyID > 0) return false;
        }
        return true;
    }

    // Every editor level that matches the current folder and search. Returns
    // nullptr when the result does not agree with the game's own count.
    CCArray* allLocalLevels() {
        if (!this->isLocal() || !Mod::get()->getSettingValue<bool>("all-local")) return nullptr;

        auto source = LocalLevelManager::get()->m_localLevels;
        if (!source) return nullptr;

        int folder = m_searchObject->m_folder;
        auto query = lowercase(m_searchObject->m_searchQuery);

        auto result = CCArray::create();
        for (auto item : CCArrayExt<CCObject*>(source)) {
            auto level = typeinfo_cast<GJGameLevel*>(item);
            if (!level) continue;
            if (folder > 0 && level->m_levelFolder != folder) continue;
            if (!query.empty() && lowercase(level->m_levelName).find(query) == std::string::npos) continue;
            result->addObject(level);
        }
        if (static_cast<int>(result->count()) != m_itemCount) return nullptr;
        return result;
    }

    void hideNode(CCNode* node) {
        if (!node || !node->isVisible()) return;
        node->setVisible(false);
        m_fields->m_hidden.push_back(node);
    }

    void restoreHidden() {
        for (auto& node : m_fields->m_hidden) node->setVisible(true);
        m_fields->m_hidden.clear();
    }

    void setVanillaListActive(bool active) {
        auto view = m_list->m_listView;
        view->setVisible(active);
        // An invisible TableView would still take drags and the mouse wheel.
        if (auto table = view->m_tableView) {
            table->setTouchEnabled(active);
            table->setMouseEnabled(active);
        }
        m_fields->m_vanillaDisabled = !active;
    }

    void refreshGrid() {
        auto fields = m_fields.self();
        this->restoreHidden();

        // removeFromParent does nothing when the game already removed them.
        if (fields->m_grid) {
            fields->m_grid->removeFromParent();
            fields->m_grid = nullptr;
        }
        if (fields->m_controls) {
            fields->m_controls->removeFromParent();
            fields->m_controls = nullptr;
        }
        if (!this->supportsGrid()) {
            if (fields->m_vanillaDisabled && m_list && m_list->m_listView) this->setVanillaListActive(true);
            return;
        }

        bool enabled = this->gridEnabled();
        this->setVanillaListActive(!enabled);
        this->createControls(enabled);
        if (!enabled) return;

        auto all = this->allLocalLevels();
        auto size = m_list->getContentSize();
        auto grid = GridView::create(size, all ? all : fields->m_pageItems.data(), savedColumns());
        grid->setPosition(size / 2);
        grid->setID("grid-view"_spr);
        // Ctrl + wheel
        grid->setZoomCallback([this](int step) { this->changeZoom(step); });
        m_list->addChild(grid, m_list->m_listView->getZOrder());
        fields->m_grid = grid;

        // Select boxes only exist in the vanilla cells. Hiding "delete selected"
        // avoids deleting levels whose selection cannot be seen.
        if (m_selectionStrip) {
            this->hideNode(m_selectionStrip->m_menu);
            this->hideNode(m_selectionStrip->m_countLabel);
        }
        if (all) {
            this->hideNode(m_leftArrow);
            this->hideNode(m_rightArrow);
            this->hideNode(m_lastBtn);
            this->hideNode(m_pageBtn);
            this->hideNode(m_countText);
        }
    }

    void createControls(bool enabled) {
        auto width = m_list->getContentWidth();
        float y = m_list->getContentHeight() + 12.f;

        // Line up with the title and keep it from running under the buttons.
        if (auto title = m_list->getChildByType<CCLabelBMFont>(0)) {
            y = title->getPositionY();
            float maxWidth = width - 150.f;
            if (title->getScaledContentWidth() > maxWidth) {
                title->setScale(title->getScale() * maxWidth / title->getScaledContentWidth());
            }
        }

        auto menu = CCMenu::create();
        menu->setPosition(0.f, 0.f);
        menu->setID("grid-controls"_spr);

        auto addButton = [&](char const* sprite, char const* id, SEL_MenuHandler callback, float x) {
            auto icon = CCSprite::create(sprite);
            if (!icon) return;
            icon->setScale(20.f / icon->getContentWidth());
            auto button = CCMenuItemSpriteExtra::create(icon, this, callback);
            button->setPosition(x, y);
            button->setID(id);
            menu->addChild(button);
        };

        addButton(
            enabled ? "vista-lista.png"_spr : "vista-iconos.png"_spr, "toggle-button"_spr,
            menu_selector(GridBrowserLayer::onToggleGrid), width - 12.f
        );
        if (enabled) {
            addButton(
                "zoom-mas.png"_spr, "zoom-in-button"_spr,
                menu_selector(GridBrowserLayer::onGridZoomIn), width - 36.f
            );
            addButton(
                "zoom-menos.png"_spr, "zoom-out-button"_spr,
                menu_selector(GridBrowserLayer::onGridZoomOut), width - 60.f
            );
        }

        m_list->addChild(menu, 100);
        m_fields->m_controls = menu;
    }

    // Positive step zooms in, which means fewer columns.
    void changeZoom(int step) {
        int current = savedColumns();
        int columns = std::clamp(current - step, MIN_COLUMNS, MAX_COLUMNS);
        if (columns == current) return;
        Mod::get()->setSettingValue<int64_t>("columns", columns);
        if (m_fields->m_grid) m_fields->m_grid->setColumns(columns);
    }

    void onGridZoomIn(CCObject*) { this->changeZoom(1); }
    void onGridZoomOut(CCObject*) { this->changeZoom(-1); }

    void onToggleGrid(CCObject*) {
        Mod::get()->setSavedValue<bool>(this->modeKey(), !this->gridEnabled());
        // This destroys the pressed button, so wait until its callback ends.
        Loader::get()->queueInMainThread([self = Ref(this)] {
            if (self->isRunning()) self->refreshGrid();
        });
    }

    $override
    void setupLevelBrowser(CCArray* items) {
        // The original replaces m_list, and with it the old grid and buttons.
        m_fields->m_pageItems = nullptr;
        this->refreshGrid();
        LevelBrowserLayer::setupLevelBrowser(items);
        m_fields->m_vanillaDisabled = false;
        m_fields->m_pageItems = items;
        this->refreshGrid();
    }

    $override
    void loadPage(GJSearchObject* object) {
        this->restoreHidden();
        LevelBrowserLayer::loadPage(object);
        // Arrows and item count are only final here.
        this->refreshGrid();
    }
};
