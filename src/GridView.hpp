#pragma once

#include <Geode/Geode.hpp>
#include <functional>
#include <unordered_map>

// Scrollable grid of levels. Handles its own taps instead of using one CCMenu
// per tile, so dragging over a tile scrolls and never opens a level by mistake.
class GridView : public geode::ScrollLayer {
public:
    static GridView* create(cocos2d::CCSize const& size, cocos2d::CCArray* levels, int columns);

    void setColumns(int columns);
    // Called with +1 (zoom in) or -1 (zoom out) on Ctrl/Cmd + mouse wheel.
    void setZoomCallback(std::function<void(int)> callback);

protected:
    explicit GridView(cocos2d::CCSize const& size);

    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    bool scrollWheel(float y, float x) override;
    void update(float dt) override;

private:
    void relayout(int firstVisible);
    // Creates the tiles on screen and drops the rest, so that hundreds of
    // levels cost the same as one page.
    void updateTiles();
    cocos2d::CCNode* createTile(GJGameLevel* level);
    cocos2d::CCRect tileRect(int index) const;
    int tileAt(cocos2d::CCPoint const& worldPoint) const;
    void setPressed(int index);
    void openLevel(int index);

    geode::Ref<cocos2d::CCArray> m_levels;
    std::unordered_map<int, cocos2d::CCNode*> m_tiles;
    std::function<void(int)> m_zoomCallback;
    cocos2d::CCSize m_tileSize;
    int m_columns = 5;
    int m_pressed = -1;
    bool m_opening = false;
};
