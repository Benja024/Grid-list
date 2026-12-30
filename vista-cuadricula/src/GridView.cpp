#include "GridView.hpp"

using namespace geode::prelude;

namespace {
    constexpr float GAP = 5.f;
    constexpr float MAX_TILE_HEIGHT = 104.f;
    constexpr float TAP_LIMIT = 8.f;
    constexpr GLubyte NORMAL_OPACITY = 90;
    constexpr GLubyte PRESSED_OPACITY = 170;

    // Demon faces used by GJDifficultySprite.
    int demonFace(int demonDifficulty) {
        switch (static_cast<DemonDifficultyType>(demonDifficulty)) {
            case DemonDifficultyType::EasyDemon: return 7;
            case DemonDifficultyType::MediumDemon: return 8;
            case DemonDifficultyType::InsaneDemon: return 9;
            case DemonDifficultyType::ExtremeDemon: return 10;
            default: return 6;
        }
    }

    char const* lengthName(int length) {
        switch (length) {
            case 0: return "Tiny";
            case 1: return "Short";
            case 2: return "Medium";
            case 3: return "Long";
            case 4: return "XL";
            case 5: return "Plat.";
            default: return "";
        }
    }

    ccColor3B colorForName(std::string const& name) {
        static constexpr std::array<ccColor3B, 8> COLORS = {{
            { 229, 83, 83 }, { 236, 140, 60 }, { 222, 184, 54 }, { 96, 178, 82 },
            { 62, 172, 168 }, { 74, 134, 226 }, { 136, 102, 222 }, { 212, 92, 172 },
        }};
        unsigned int hash = 2166136261u;
        for (unsigned char c : name) hash = (hash ^ c) * 16777619u;
        return COLORS[hash % COLORS.size()];
    }

    CCNode* difficultyIcon(GJGameLevel* level) {
        int face = level->getAverageDifficulty();
        if (level->m_autoLevel) face = -1;
        else if (level->m_demon.value() > 0) face = demonFace(level->m_demonDifficulty);

        auto sprite = GJDifficultySprite::create(face, GJDifficultyName::Short);
        if (sprite) sprite->updateFeatureStateFromLevel(level);
        return sprite;
    }

    // Unpublished levels have no difficulty: they would all show the same gray
    // face. A color and the first letter tell them apart, like folder icons.
    CCNode* editorIcon(GJGameLevel* level) {
        auto square = NineSlice::create("square02b_001.png");
        square->setScaleMultiplier(.4f);
        square->setContentSize({ 40.f, 40.f });
        square->setColor(colorForName(level->m_levelName));

        auto name = std::string(level->m_levelName);
        char first = name.empty() ? '?' : name[0];
        if (first >= 'a' && first <= 'z') first -= 'a' - 'A';

        auto letter = CCLabelBMFont::create(std::string(1, first).c_str(), "bigFont.fnt");
        letter->setPosition(20.f, 21.f);
        square->addChild(letter);
        return square;
    }

    void addLabel(CCNode* parent, std::string const& text, char const* font, CCPoint pos, float maxWidth, float scale) {
        auto label = CCLabelBMFont::create(text.c_str(), font);
        label->limitLabelWidth(maxWidth, scale, .05f);
        label->setPosition(pos);
        parent->addChild(label, 2);
    }
}

GridView::GridView(CCSize const& size) :
    ScrollLayer({ 0.f, 0.f, size.width, size.height }, true, true) {}

GridView* GridView::create(CCSize const& size, CCArray* levels, int columns) {
    auto ret = new GridView(size);
    ret->autorelease();
    ret->m_levels = levels;
    ret->m_columns = columns;
    ret->relayout(0);
    ret->scheduleUpdate();
    return ret;
}

void GridView::setZoomCallback(std::function<void(int)> callback) {
    m_zoomCallback = std::move(callback);
}

void GridView::setColumns(int columns) {
    // Keep the levels that are on screen on screen.
    int row = static_cast<int>(std::max(0.f, this->getScrollFromTop()) / (m_tileSize.height + GAP));
    int firstVisible = row * m_columns;
    m_columns = columns;
    this->relayout(firstVisible);
}

void GridView::relayout(int firstVisible) {
    this->setPressed(-1);
    m_contentLayer->removeAllChildren();
    m_tiles.clear();

    auto view = this->getContentSize();
    float width = (view.width - GAP * (m_columns + 1)) / m_columns;
    m_tileSize = CCSize(width, std::min(width * 1.2f, MAX_TILE_HEIGHT));

    int count = static_cast<int>(m_levels->count());
    int rows = (count + m_columns - 1) / m_columns;
    float height = std::max(view.height, rows * (m_tileSize.height + GAP) + GAP);
    m_contentLayer->setContentSize({ view.width, height });

    this->scrollToFromTop((firstVisible / m_columns) * (m_tileSize.height + GAP));
    this->updateTiles();
}

CCRect GridView::tileRect(int index) const {
    int column = index % m_columns;
    int row = index / m_columns;
    return {
        GAP + column * (m_tileSize.width + GAP),
        m_contentLayer->getContentHeight() - (row + 1) * (m_tileSize.height + GAP),
        m_tileSize.width,
        m_tileSize.height,
    };
}

void GridView::updateTiles() {
    int count = static_cast<int>(m_levels->count());
    float rowHeight = m_tileSize.height + GAP;
    float top = this->getScrollFromTop();

    int firstRow = std::max(0, static_cast<int>(std::floor(top / rowHeight)));
    int lastRow = static_cast<int>(std::floor((top + this->getContentHeight()) / rowHeight));
    int first = firstRow * m_columns;
    int last = std::min(count - 1, (lastRow + 1) * m_columns - 1);

    for (auto it = m_tiles.begin(); it != m_tiles.end();) {
        if (it->first < first || it->first > last) {
            it->second->removeFromParent();
            it = m_tiles.erase(it);
        }
        else ++it;
    }
    for (int i = first; i <= last; i++) {
        if (m_tiles.contains(i)) continue;
        auto tile = this->createTile(static_cast<GJGameLevel*>(m_levels->objectAtIndex(i)));
        tile->setPosition(this->tileRect(i).origin);
        m_contentLayer->addChild(tile);
        m_tiles[i] = tile;
    }
}

void GridView::update(float dt) {
    ScrollLayer::update(dt);
    this->updateTiles();
}

CCNode* GridView::createTile(GJGameLevel* level) {
    float w = m_tileSize.width;
    float h = m_tileSize.height;
    bool isEditorLevel = level->m_levelType == GJLevelType::Editor;
    bool showDetails = w >= 50.f;

    auto tile = CCNode::create();
    tile->setContentSize(m_tileSize);

    auto bg = NineSlice::create("square02b_001.png");
    bg->setScaleMultiplier(.3f);
    bg->setContentSize(m_tileSize);
    bg->setAnchorPoint({ 0.f, 0.f });
    bg->setColor({ 0, 0, 0 });
    bg->setOpacity(NORMAL_OPACITY);
    bg->setID("background");
    tile->addChild(bg);

    // From the bottom up: details, name, icon.
    float nameY = h * (showDetails ? .27f : .14f);
    float iconY = h * (showDetails ? .64f : .60f);
    float iconSize = std::min(w * .62f, h * .5f);

    if (auto icon = isEditorLevel ? editorIcon(level) : difficultyIcon(level)) {
        auto size = icon->getContentSize();
        icon->setAnchorPoint({ .5f, .5f });
        icon->setScale(iconSize / std::max(size.width, size.height));
        icon->setPosition(w / 2, iconY);
        tile->addChild(icon, 1);
    }

    addLabel(tile, level->m_levelName, "bigFont.fnt", { w / 2, nameY }, w - 6.f, std::min(.5f, h / 200.f));

    // Search results carry no progress, the saved copy does.
    auto saved = level;
    if (!isEditorLevel) {
        if (auto copy = GameLevelManager::get()->getSavedLevel(level->m_levelID.value())) saved = copy;
    }

    if (showDetails) {
        std::string details = isEditorLevel
            ? std::string(lengthName(level->m_levelLength))
            : std::string(level->m_creatorName);
        if (!isEditorLevel && details.empty()) details = "-";
        addLabel(tile, details, "goldFont.fnt", { w / 2, h * .11f }, w - 8.f, std::min(.45f, h / 230.f));
    }

    if (!isEditorLevel && level->m_stars.value() > 0) {
        float scale = std::min(.45f, w / 150.f);
        auto icon = CCSprite::createWithSpriteFrameName(
            level->isPlatformer() ? "moon_small01_001.png" : "star_small01_001.png"
        );
        if (icon) {
            icon->setScale(scale * 1.6f);
            icon->setPosition({ w - 7.f, h - 7.f });
            tile->addChild(icon, 2);
        }
        auto stars = CCLabelBMFont::create(std::to_string(level->m_stars.value()).c_str(), "bigFont.fnt");
        stars->setScale(scale);
        stars->setAnchorPoint({ 1.f, .5f });
        stars->setPosition({ w - 7.f - 14.f * scale, h - 7.f });
        tile->addChild(stars, 2);
    }

    bool done = isEditorLevel
        ? level->m_isVerified.value() > 0
        : GameStatsManager::get()->hasCompletedLevel(level);
    if (done) {
        if (auto check = CCSprite::createWithSpriteFrameName("GJ_completesIcon_001.png")) {
            check->setScale(std::min(.5f, w / 140.f));
            check->setPosition({ 8.f, h - 8.f });
            tile->addChild(check, 2);
        }
    }
    else if (!isEditorLevel && showDetails && saved->m_normalPercent.value() > 0) {
        auto percent = CCLabelBMFont::create(
            fmt::format("{}%", saved->m_normalPercent.value()).c_str(), "bigFont.fnt"
        );
        percent->setScale(.28f);
        percent->setAnchorPoint({ 0.f, .5f });
        percent->setPosition({ 4.f, h - 7.f });
        tile->addChild(percent, 2);
    }

    return tile;
}

int GridView::tileAt(CCPoint const& worldPoint) const {
    auto point = m_contentLayer->convertToNodeSpace(worldPoint);
    for (auto const& [index, tile] : m_tiles) {
        if (this->tileRect(index).containsPoint(point)) return index;
    }
    return -1;
}

void GridView::setPressed(int index) {
    auto setOpacity = [this](int i, GLubyte opacity) {
        auto it = m_tiles.find(i);
        if (it == m_tiles.end()) return;
        if (auto bg = typeinfo_cast<NineSlice*>(it->second->getChildByID("background"))) {
            bg->setOpacity(opacity);
        }
    };
    setOpacity(m_pressed, NORMAL_OPACITY);
    m_pressed = index;
    setOpacity(m_pressed, PRESSED_OPACITY);
}

bool GridView::ccTouchBegan(CCTouch* touch, CCEvent* event) {
    if (!ScrollLayer::ccTouchBegan(touch, event)) return false;
    this->setPressed(this->tileAt(touch->getLocation()));
    return true;
}

void GridView::ccTouchMoved(CCTouch* touch, CCEvent* event) {
    ScrollLayer::ccTouchMoved(touch, event);
    if (touch->getLocation().getDistance(touch->getStartLocation()) > TAP_LIMIT) this->setPressed(-1);
}

void GridView::ccTouchEnded(CCTouch* touch, CCEvent* event) {
    ScrollLayer::ccTouchEnded(touch, event);
    int index = m_pressed;
    this->setPressed(-1);
    if (index >= 0) this->openLevel(index);
}

void GridView::ccTouchCancelled(CCTouch* touch, CCEvent* event) {
    ScrollLayer::ccTouchCancelled(touch, event);
    this->setPressed(-1);
}

bool GridView::scrollWheel(float y, float x) {
#ifdef GEODE_IS_DESKTOP
    auto keyboard = CCKeyboardDispatcher::get();
    if (m_zoomCallback && (keyboard->getControlKeyPressed() || keyboard->getCommandKeyPressed())) {
        auto mouse = this->convertToNodeSpace(cocos::getMousePos());
        if (!nodeIsVisible(this) || !CCRect({ 0.f, 0.f }, this->getContentSize()).containsPoint(mouse)) return false;
        if (y != 0.f) m_zoomCallback(y < 0.f ? 1 : -1);
        return true;
    }
#endif
    return ScrollLayer::scrollWheel(y, x);
}

void GridView::openLevel(int index) {
    if (m_opening || index >= static_cast<int>(m_levels->count())) return;
    m_opening = true;

    auto level = static_cast<GJGameLevel*>(m_levels->objectAtIndex(index));

    auto scene = level->m_levelType == GJLevelType::Editor
        ? EditLevelLayer::scene(level)
        : LevelInfoLayer::scene(level, false);
    CCDirector::get()->replaceScene(CCTransitionFade::create(.5f, scene));
}
