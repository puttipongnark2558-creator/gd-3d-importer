#include "ImporterPopup.hpp"

namespace {
    constexpr float W = 460.f;
    constexpr float H = 310.f;
    constexpr float kPi = 3.14159265f;
    constexpr int kMaxEdges = 6000;

    constexpr ccColor3B kBlue   {60, 90, 200};
    constexpr ccColor3B kGreen  {40, 190, 110};
    constexpr ccColor3B kLabel  {190, 230, 255};
    constexpr ccColor3B kNeon   {0, 220, 255};

    CCMenuItemSpriteExtra* makeBtn(char const* text, float w, float h, ccColor3B col, float labelScale,
                                   CCObject* target, SEL_MenuHandler sel, int tag) {
        auto bg = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
        bg->setContentSize({w, h});
        bg->setColor(col);
        auto lbl = CCLabelBMFont::create(text, "bigFont.fnt");
        lbl->setScale(labelScale);
        lbl->limitLabelWidth(w - 8.f, labelScale, 0.1f);
        lbl->setPosition({w / 2.f, h / 2.f});
        bg->addChild(lbl);
        auto btn = CCMenuItemSpriteExtra::create(bg, nullptr, target, sel);
        btn->setTag(tag);
        return btn;
    }

    void alertBox(char const* title, std::string const& msg) {
        FLAlertLayer::create(title, msg, "OK")->show();
    }

    std::filesystem::path fromUtf8(std::string const& s) {
        return std::filesystem::path(std::u8string(s.begin(), s.end()));
    }

    bool isModelFile(std::filesystem::path const& p) {
        std::string e = p.extension().string();
        std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return e == ".obj" || e == ".gd3d";
    }
}

ImporterPopup* ImporterPopup::create(LevelEditorLayer* editor) {
    auto ret = new ImporterPopup();
    if (ret->init(editor)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

std::filesystem::path ImporterPopup::modelsDir() {
    // Geode 6 returns its own path type (UTF-8). Convert so we can use std::filesystem here.
    return fromUtf8(Mod::get()->getSaveDir().string()) / "models";
}

std::vector<std::filesystem::path> ImporterPopup::searchDirs() {
    std::vector<std::filesystem::path> dirs;
    dirs.push_back(modelsDir());
#if defined(GEODE_IS_WINDOWS)
    if (auto up = std::getenv("USERPROFILE")) dirs.push_back(fromUtf8(up) / "Downloads");
#elif defined(GEODE_IS_ANDROID)
    dirs.push_back("/storage/emulated/0/Download");
#endif
    auto extra = Mod::get()->getSettingValue<std::string>("extra-folder");
    if (!extra.empty()) dirs.push_back(fromUtf8(extra));
    return dirs;
}

g3d::Keys ImporterPopup::readKeys() const {
    auto mod = Mod::get();
    g3d::Keys k;
    k.dotId = static_cast<int>(mod->getSettingValue<int64_t>("dot-object-id"));
    k.vertexMode = static_cast<int>(mod->getSettingValue<int64_t>("key-vertex-mode"));
    k.corner[0] = static_cast<int>(mod->getSettingValue<int64_t>("key-corner-bl"));
    k.corner[1] = static_cast<int>(mod->getSettingValue<int64_t>("key-corner-br"));
    k.corner[2] = static_cast<int>(mod->getSettingValue<int64_t>("key-corner-tl"));
    k.corner[3] = static_cast<int>(mod->getSettingValue<int64_t>("key-corner-tr"));
    return k;
}

g3d::View ImporterPopup::makeView(float size, float yawExtraDeg) const {
    g3d::View v;
    v.yaw = (static_cast<float>(m_yawDeg) + yawExtraDeg) * kPi / 180.f;
    v.pitch = static_cast<float>(m_pitchDeg) * kPi / 180.f;
    v.size = size;
    v.perspective = m_persp;
    return v;
}

void ImporterPopup::saveState() {
    auto mod = Mod::get();
    mod->setSavedValue<int64_t>("size", m_sizeBlocks);
    mod->setSavedValue<int64_t>("yaw", m_yawDeg);
    mod->setSavedValue<int64_t>("pitch", m_pitchDeg);
    mod->setSavedValue<int64_t>("group", m_groupStart);
    mod->setSavedValue<int64_t>("maxdots", m_maxDots);
    mod->setSavedValue<bool>("persp", m_persp);
    mod->setSavedValue<bool>("grad", m_grad);
    mod->setSavedValue<bool>("cull", m_cull);
    mod->setSavedValue<bool>("spin", m_spin);
}

bool ImporterPopup::init(LevelEditorLayer* editor) {
    if (!Popup::init(W, H)) return false;
    m_editor = editor;
    this->setTitle("3D Importer");

    // Remembered settings from last time.
    auto mod = Mod::get();
    m_sizeBlocks = static_cast<int>(mod->getSavedValue<int64_t>("size", 12));
    m_yawDeg = static_cast<int>(mod->getSavedValue<int64_t>("yaw", 25));
    m_pitchDeg = static_cast<int>(mod->getSavedValue<int64_t>("pitch", -15));
    m_groupStart = static_cast<int>(mod->getSavedValue<int64_t>("group", mod->getSettingValue<int64_t>("group-start")));
    m_maxDots = static_cast<int>(mod->getSavedValue<int64_t>("maxdots", 400));
    m_persp = mod->getSavedValue<bool>("persp", true);
    m_grad = mod->getSavedValue<bool>("grad", true);
    m_cull = mod->getSavedValue<bool>("cull", true);
    m_spin = mod->getSavedValue<bool>("spin", true);

    // Where the popup's center sits in the button menu's own coordinates.
    auto probe = CCNode::create();
    m_mainLayer->addChildAtPosition(probe, Anchor::Center);
    m_origin = m_buttonMenu->convertToNodeSpace(m_mainLayer->convertToWorldSpace(probe->getPosition()));
    probe->removeFromParent();

    auto at = [this](CCNode* n, float dx, float dy) {
        n->setPosition(m_origin + ccp(dx, dy));
        m_buttonMenu->addChild(n);
    };

    // ---- Preview panel (left) ----
    auto glow = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
    glow->setContentSize({186.f, 186.f});
    glow->setColor(kNeon);
    glow->setOpacity(150);
    m_mainLayer->addChildAtPosition(glow, Anchor::Center, {-125.f, 10.f});

    auto panel = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
    panel->setContentSize({180.f, 180.f});
    panel->setColor({8, 12, 28});
    panel->setOpacity(235);
    m_mainLayer->addChildAtPosition(panel, Anchor::Center, {-125.f, 10.f});

    m_draw = CCDrawNode::create();
    m_mainLayer->addChildAtPosition(m_draw, Anchor::Center, {-125.f, 10.f});

    m_statsLbl = CCLabelBMFont::create("", "bigFont.fnt");
    m_statsLbl->setScale(0.3f);
    m_statsLbl->setColor(kNeon);
    m_mainLayer->addChildAtPosition(m_statsLbl, Anchor::Center, {-125.f, -97.f});

    auto hint = CCLabelBMFont::create("Export from Blender as .obj and\nsave it in Downloads. Tap R.", "chatFont.fnt");
    hint->setScale(0.55f);
    hint->setOpacity(150);
    m_mainLayer->addChildAtPosition(hint, Anchor::Center, {-125.f, -126.f});

    // ---- Controls (right) ----
    auto mkLabel = [this](char const* t, float scale, float x, float y) {
        auto l = CCLabelBMFont::create(t, "bigFont.fnt");
        l->setScale(scale);
        l->setAnchorPoint({0.f, 0.5f});
        l->setColor(kLabel);
        m_mainLayer->addChildAtPosition(l, Anchor::Center, {x, y});
        return l;
    };
    auto mkValue = [this](float x, float y) {
        auto l = CCLabelBMFont::create("0", "bigFont.fnt");
        l->setScale(0.45f);
        m_mainLayer->addChildAtPosition(l, Anchor::Center, {x, y});
        return l;
    };

    float y = 100.f;
    mkLabel("Model", 0.42f, -18.f, y);
    at(makeBtn("R", 24, 24, {200, 120, 40}, 0.55f, this, menu_selector(ImporterPopup::onAdjust), 13), 52.f, y);
    at(makeBtn("<", 28, 24, kBlue, 0.6f, this, menu_selector(ImporterPopup::onAdjust), 1), 90.f, y);
    m_fileLbl = mkValue(143.f, y);
    at(makeBtn(">", 28, 24, kBlue, 0.6f, this, menu_selector(ImporterPopup::onAdjust), 2), 196.f, y);

    auto row = [&](char const* name, int decTag, int incTag, CCLabelBMFont*& val) {
        y -= 27.f;
        mkLabel(name, 0.42f, -18.f, y);
        at(makeBtn("-", 28, 24, kBlue, 0.6f, this, menu_selector(ImporterPopup::onAdjust), decTag), 105.f, y);
        val = mkValue(143.f, y);
        at(makeBtn("+", 28, 24, kBlue, 0.6f, this, menu_selector(ImporterPopup::onAdjust), incTag), 181.f, y);
    };
    row("Size (blocks)", 3, 4, m_sizeLbl);
    row("Yaw", 5, 6, m_yawLbl);
    row("Pitch", 7, 8, m_pitchLbl);
    row("Max dots", 11, 12, m_maxLbl);
    row("Start group", 9, 10, m_groupLbl);

    auto toggle = [&](char const* text, float x, float ty, int tag, bool on) {
        auto t = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ImporterPopup::onToggle), 0.6f);
        t->setTag(tag);
        t->toggle(on);
        at(t, x, ty);
        mkLabel(text, 0.34f, x + 16.f, ty);
    };
    toggle("Perspective", -6.f, -62.f, 20, m_persp);
    toggle("Gradients", 102.f, -62.f, 21, m_grad);
    toggle("Cull back", -6.f, -86.f, 22, m_cull);
    toggle("Auto-spin", 102.f, -86.f, 23, m_spin);

    at(makeBtn("Import to Editor", 200, 34, kGreen, 0.55f, this, menu_selector(ImporterPopup::onImport), 30), 98.f, -127.f);

    this->scanFiles();
    this->loadCurrent();
    this->refresh();
    this->scheduleUpdate();
    return true;
}

void ImporterPopup::scanFiles() {
    // Remember what was selected so a refresh keeps it.
    std::filesystem::path previous;
    if (!m_files.empty() && m_fileIdx < static_cast<int>(m_files.size())) previous = m_files[m_fileIdx];

    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> found;
    std::error_code ec;
    std::filesystem::create_directories(modelsDir(), ec);

    for (auto const& dir : searchDirs()) {
        std::error_code e1;
        if (!std::filesystem::is_directory(dir, e1)) continue;
        for (auto it = std::filesystem::directory_iterator(dir, e1);
             !e1 && it != std::filesystem::directory_iterator(); it.increment(e1)) {
            std::error_code e2;
            if (!it->is_regular_file(e2) || !isModelFile(it->path())) continue;
            auto t = std::filesystem::last_write_time(it->path(), e2);
            found.emplace_back(t, it->path());
        }
    }
    // Newest first, so the file you just exported from Blender is the first one.
    std::sort(found.begin(), found.end(), [](auto const& a, auto const& b) { return a.first > b.first; });

    m_files.clear();
    for (auto& f : found) m_files.push_back(f.second);

    if (m_files.empty()) {
        auto sample = modelsDir() / "sample_cube.gd3d";
        std::ofstream out(sample);
        if (out) {
            out << g3d::sampleCube();
            out.close();
            m_files.push_back(sample);
        }
    }

    m_fileIdx = 0;
    if (!previous.empty()) {
        auto it = std::find(m_files.begin(), m_files.end(), previous);
        if (it != m_files.end()) m_fileIdx = static_cast<int>(it - m_files.begin());
    }
}

void ImporterPopup::loadCurrent() {
    m_hasModel = false;
    if (m_files.empty()) return;
    std::string err;
    g3d::Model model;
    if (g3d::loadModel(m_files[m_fileIdx], model, err)) {
        m_model = std::move(model);
        m_hasModel = true;
    } else {
        alertBox("3D Importer", "Couldn't load " + m_files[m_fileIdx].filename().string() + ":\n" + err);
    }
}

void ImporterPopup::changeFile(int dir) {
    if (m_files.empty()) return;
    int n = static_cast<int>(m_files.size());
    m_fileIdx = ((m_fileIdx + dir) % n + n) % n;
    this->loadCurrent();
}

void ImporterPopup::rebuildWork() {
    if (!m_hasModel) { m_work = g3d::Model{}; return; }
    // Never ask for more dots than there are free group IDs (GD stops at 9999).
    int cap = std::min(m_maxDots, 10000 - m_groupStart);
    cap = std::max(cap, 4);
    m_work = g3d::simplify(m_model, cap);
}

void ImporterPopup::refresh() {
    this->rebuildWork();

    std::string name = m_files.empty() ? "none" : m_files[m_fileIdx].filename().string();
    m_fileLbl->setString(name.c_str());
    m_fileLbl->limitLabelWidth(70.f, 0.45f, 0.1f);
    m_sizeLbl->setString(std::to_string(m_sizeBlocks).c_str());
    m_yawLbl->setString(std::to_string(m_yawDeg).c_str());
    m_pitchLbl->setString(std::to_string(m_pitchDeg).c_str());
    m_maxLbl->setString(std::to_string(m_maxDots).c_str());
    m_groupLbl->setString(std::to_string(m_groupStart).c_str());

    if (m_hasModel) {
        auto plan = g3d::buildPlan(m_work, makeView(m_sizeBlocks * 30.f, 0.f), m_grad, m_cull,
                                   static_cast<int>(Mod::get()->getSettingValue<int64_t>("max-gradients")));
        std::string s = "Dots " + std::to_string(plan.used.size());
        if (m_work.verts.size() < m_model.verts.size()) s += " (of " + std::to_string(m_model.verts.size()) + ")";
        s += "  |  Grads " + std::to_string(plan.grads.size());
        m_statsLbl->setString(s.c_str());
        m_statsLbl->limitLabelWidth(172.f, 0.3f, 0.1f);
        m_statsLbl->setColor(kNeon);
    } else {
        m_statsLbl->setString("No model loaded");
        m_statsLbl->setColor({255, 90, 90});
    }
    this->drawPreview();
}

void ImporterPopup::update(float dt) {
    if (m_spin && m_hasModel) {
        m_spinDeg += dt * 40.f;
        if (m_spinDeg > 360.f) m_spinDeg -= 360.f;
        this->drawPreview();
    }
}

void ImporterPopup::drawPreview() {
    m_draw->clear();
    if (!m_hasModel) return;

    auto view = makeView(62.f, m_spin ? m_spinDeg : 0.f);
    auto const& vs = m_work.verts;
    std::vector<g3d::P2> p(vs.size());
    for (size_t i = 0; i < vs.size(); i++) p[i] = g3d::project(vs[i], view);

    int edges = 0;
    for (auto const& f : m_work.faces) {
        if (m_cull && g3d::signedArea(f, p) <= 0.f) continue;
        for (int k = 0; k < f.n; k++) {
            auto const& a = p[f.idx[k]];
            auto const& b = p[f.idx[(k + 1) % f.n]];
            float t = std::clamp((a.z + b.z) * 0.25f + 0.5f, 0.f, 1.f);
            ccColor4F col{t, 0.85f - 0.5f * t, 1.f, 0.95f};
            m_draw->drawSegment({a.x, a.y}, {b.x, b.y}, 0.7f, col);
            if (++edges >= kMaxEdges) break;
        }
        if (edges >= kMaxEdges) break;
    }
    int dots = 0;
    for (auto const& q : p) {
        m_draw->drawDot({q.x, q.y}, 1.5f, {1.f, 1.f, 1.f, 0.9f});
        if (++dots >= 3000) break;
    }
}

void ImporterPopup::onAdjust(CCObject* sender) {
    int tag = static_cast<CCNode*>(sender)->getTag();
    switch (tag) {
        case 1: this->changeFile(-1); break;
        case 2: this->changeFile(1); break;
        case 3: m_sizeBlocks = std::max(2, m_sizeBlocks - 1); break;
        case 4: m_sizeBlocks = std::min(300, m_sizeBlocks + 1); break;
        case 5: m_yawDeg = (m_yawDeg - 5 + 360) % 360; break;
        case 6: m_yawDeg = (m_yawDeg + 5) % 360; break;
        case 7: m_pitchDeg = std::max(-90, m_pitchDeg - 5); break;
        case 8: m_pitchDeg = std::min(90, m_pitchDeg + 5); break;
        case 9: m_groupStart = std::max(1, m_groupStart - 100); break;
        case 10: m_groupStart = std::min(9900, m_groupStart + 100); break;
        case 11: m_maxDots = std::max(50, m_maxDots - 100); break;
        case 12: m_maxDots = std::min(9000, m_maxDots + 100); break;
        case 13: this->scanFiles(); this->loadCurrent(); break;
        default: break;
    }
    this->saveState();
    this->refresh();
}

void ImporterPopup::onToggle(CCObject* sender) {
    // GD fires the callback before the toggler flips, so track state ourselves.
    int tag = static_cast<CCNode*>(sender)->getTag();
    switch (tag) {
        case 20: m_persp = !m_persp; break;
        case 21: m_grad = !m_grad; break;
        case 22: m_cull = !m_cull; break;
        case 23: m_spin = !m_spin; break;
        default: break;
    }
    this->saveState();
    this->refresh();
}

void ImporterPopup::onImport(CCObject*) {
    if (!m_hasModel || !m_editor) {
        alertBox("3D Importer", "Load a model first.");
        return;
    }

    this->rebuildWork();
    auto plan = g3d::buildPlan(m_work, makeView(m_sizeBlocks * 30.f, 0.f), m_grad, m_cull,
                               static_cast<int>(Mod::get()->getSettingValue<int64_t>("max-gradients")));
    int dots = static_cast<int>(plan.used.size());
    int grads = static_cast<int>(plan.grads.size());

    if (m_groupStart + dots - 1 > 9999) {
        alertBox("3D Importer", "Not enough free group IDs. Lower the start group or Max dots.");
        return;
    }

    auto win = CCDirector::get()->getWinSize();
    auto c = m_editor->m_objectLayer->convertToNodeSpace(ccp(win.width / 2.f, win.height / 2.f));

    std::string str = g3d::buildObjectString(plan, c.x, c.y, m_groupStart, readKeys());
    m_editor->createObjectsFromString(str, true, true);

    alertBox("3D Importer",
             "Imported " + std::to_string(dots) + " dots and " + std::to_string(grads) +
             " gradient triggers (groups " + std::to_string(m_groupStart) + "-" +
             std::to_string(m_groupStart + dots - 1) + ").\nThe gradient triggers sit 3 blocks left of the model.");
}
