#pragma once
#include <Geode/Geode.hpp>
#include "Model.hpp"

using namespace geode::prelude;

class ImporterPopup : public geode::Popup {
public:
    static ImporterPopup* create(LevelEditorLayer* editor);

protected:
    bool init(LevelEditorLayer* editor);
    void update(float dt) override;

    void onAdjust(CCObject* sender);
    void onToggle(CCObject* sender);
    void onImport(CCObject* sender);
    void onLearn(CCObject* sender);
    void onTest(CCObject* sender);
    void onInfo(CCObject* sender);
    g3d::BlockPlan makeBlocks() const;

    void scanFiles();
    void loadCurrent();
    void changeFile(int dir);
    void refresh();
    void drawPreview();
    g3d::View makeView(float size, float yawExtraDeg) const;
    g3d::Keys readKeys() const;
    int paletteCount() const;
    g3d::Plan makePlan() const;
    static std::filesystem::path modelsDir();
    static std::vector<std::filesystem::path> searchDirs();
    void rebuildWork();
    void saveState();

    LevelEditorLayer* m_editor = nullptr;

    g3d::Model m_model; // as loaded
    g3d::Model m_blockSrc; // capped copy used by Blocks mode
    g3d::BlockPlan m_blocks;
    g3d::Model m_work;  // after auto-simplify (what gets previewed + imported)
    bool m_hasModel = false;
    bool m_builtin = false;       // showing the cube that is built into the mod
    std::string m_scanLog;        // what the last scan saw (shown by the Info button)
    std::vector<std::filesystem::path> m_files;
    int m_fileIdx = 0;

    int m_sizeBlocks = 20;
    int m_yawDeg = 25;
    int m_pitchDeg = -15;
    int m_groupStart = 1000;
    int m_maxDots = 2000;
    bool m_persp = true;
    bool m_grad = true;
    bool m_cull = true;
    bool m_spin = true;
    bool m_colors = true;
    bool m_shade = true;
    bool m_wire = true;
    bool m_blockMode = false; // gradient mode is the main mode
    float m_spinDeg = 0.f;

    CCPoint m_origin{0, 0};
    CCDrawNode* m_draw = nullptr;
    CCLabelBMFont* m_fileLbl = nullptr;
    CCLabelBMFont* m_sizeLbl = nullptr;
    CCLabelBMFont* m_yawLbl = nullptr;
    CCLabelBMFont* m_pitchLbl = nullptr;
    CCLabelBMFont* m_groupLbl = nullptr;
    CCLabelBMFont* m_maxLbl = nullptr;
    CCLabelBMFont* m_statsLbl = nullptr;
};
