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

    void scanFiles();
    void loadCurrent();
    void changeFile(int dir);
    void refresh();
    void drawPreview();
    g3d::View makeView(float size, float yawExtraDeg) const;
    g3d::Keys readKeys() const;
    static std::filesystem::path modelsDir();

    LevelEditorLayer* m_editor = nullptr;

    g3d::Model m_model;
    bool m_hasModel = false;
    std::vector<std::filesystem::path> m_files;
    int m_fileIdx = 0;

    int m_sizeBlocks = 12;
    int m_yawDeg = 25;
    int m_pitchDeg = -15;
    int m_groupStart = 1000;
    bool m_persp = true;
    bool m_grad = true;
    bool m_cull = true;
    bool m_spin = true;
    float m_spinDeg = 0.f;

    CCPoint m_origin{0, 0};
    CCDrawNode* m_draw = nullptr;
    CCLabelBMFont* m_fileLbl = nullptr;
    CCLabelBMFont* m_sizeLbl = nullptr;
    CCLabelBMFont* m_yawLbl = nullptr;
    CCLabelBMFont* m_pitchLbl = nullptr;
    CCLabelBMFont* m_groupLbl = nullptr;
    CCLabelBMFont* m_statsLbl = nullptr;
};
