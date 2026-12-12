#include "ImporterPopup.hpp"

namespace {
    constexpr float W = 460.f;
    constexpr float H = 330.f;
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

    using KV = std::vector<std::pair<std::string, std::string>>;

    KV splitKV(std::string s) {
        while (!s.empty() && (s.back() == ';' || s.back() == '\n' || s.back() == ' ')) s.pop_back();
        std::vector<std::string> parts;
        size_t st = 0;
        while (true) {
            size_t c = s.find(',', st);
            parts.push_back(s.substr(st, c == std::string::npos ? std::string::npos : c - st));
            if (c == std::string::npos) break;
            st = c + 1;
        }
        KV out;
        for (size_t i = 0; i + 1 < parts.size(); i += 2) out.emplace_back(parts[i], parts[i + 1]);
        return out;
    }

    std::string valueOf(KV const& kv, std::string const& key) {
        for (auto const& p : kv) if (p.first == key) return p.second;
        return "";
    }

    // key whose value is exactly `val` (0 if none or ambiguous)
    int keyWithValue(KV const& kv, std::string const& val) {
        int found = 0, count = 0;
        for (auto const& p : kv) if (p.second == val) { found = std::atoi(p.first.c_str()); count++; }
        return count == 1 ? found : 0;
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
    // First folder we can really create + write into. Cached after the first call.
    static std::filesystem::path chosen;
    if (!chosen.empty()) return chosen;

    std::vector<std::filesystem::path> candidates;
    candidates.push_back(fromUtf8(Mod::get()->getSaveDir().string()) / "models");
#if defined(GEODE_IS_ANDROID)
    candidates.push_back("/storage/emulated/0/Android/media/com.geode.launcher/save/misterlope.gd3dimporter/models");
    candidates.push_back("/storage/emulated/0/Android/media/com.geode.launcher/gd3d-models");
#endif
    for (auto const& cand : candidates) {
        std::error_code ec;
        std::filesystem::create_directories(cand, ec);
        auto probe = cand / ".probe";
        std::ofstream t(probe);
        if (t) {
            t << "ok";
            t.close();
            std::filesystem::remove(probe, ec);
            chosen = cand;
            return chosen;
        }
    }
    chosen = candidates.front(); // nothing writable; still report it in the Info box
    return chosen;
}

std::vector<std::filesystem::path> ImporterPopup::searchDirs() {
    std::vector<std::filesystem::path> dirs;
    dirs.push_back(modelsDir());
#if defined(GEODE_IS_WINDOWS)
    if (auto up = std::getenv("USERPROFILE")) dirs.push_back(fromUtf8(up) / "Downloads");
#elif defined(GEODE_IS_ANDROID)
    dirs.push_back("/storage/emulated/0/Download");
    dirs.push_back("/storage/emulated/0/Android/media/com.geode.launcher");
#endif
    auto extra = Mod::get()->getSettingValue<std::string>("extra-folder");
    if (!extra.empty()) dirs.push_back(fromUtf8(extra));
    return dirs;
}

g3d::Keys ImporterPopup::readKeys() const {
    auto mod = Mod::get();
    // A value learned from a real object in your editor ("Learn keys") beats the settings default.
    auto pick = [&](char const* learned, char const* setting) {
        int64_t l = mod->getSavedValue<int64_t>(learned, 0);
        return static_cast<int>(l > 0 ? l : mod->getSettingValue<int64_t>(setting));
    };
    g3d::Keys k;
    k.dotId = pick("L_dot", "dot-object-id");
    k.vertexMode = pick("L_vm", "key-vertex-mode");
    k.corner[0] = pick("L_bl", "key-corner-bl");
    k.corner[1] = pick("L_br", "key-corner-br");
    k.corner[2] = pick("L_tl", "key-corner-tl");
    k.corner[3] = pick("L_tr", "key-corner-tr");
    k.colorChannelStart = static_cast<int>(mod->getSettingValue<int64_t>("color-start-channel"));
    k.gradColor1 = pick("L_c1", "key-grad-color1");
    k.gradColor2 = pick("L_c2", "key-grad-color2");
    k.lineId = static_cast<int>(mod->getSettingValue<int64_t>("line-object-id"));
    k.blockId = static_cast<int>(mod->getSettingValue<int64_t>("block-object-id"));
    k.lineThickness = static_cast<float>(mod->getSettingValue<int64_t>("line-thickness"));
    return k;
}

g3d::BlockPlan ImporterPopup::makeBlocks() const {
    return g3d::renderBlocks(m_blockSrc, makeView(m_sizeBlocks * 30.f, 0.f), m_cull, m_colors, m_shade,
                             this->paletteCount(), m_maxDots);
}

int ImporterPopup::paletteCount() const {
    auto mod = Mod::get();
    int want = static_cast<int>(mod->getSettingValue<int64_t>("palette-size"));
    int start = static_cast<int>(mod->getSettingValue<int64_t>("color-start-channel"));
    return std::max(1, std::min(want, 1000 - start)); // GD color channels stop at 999
}

g3d::Plan ImporterPopup::makePlan() const {
    return g3d::buildPlan(m_work, makeView(m_sizeBlocks * 30.f, 0.f), m_grad, m_cull,
                          static_cast<int>(Mod::get()->getSettingValue<int64_t>("max-gradients")),
                          m_colors, m_shade, this->paletteCount(), m_wire);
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
    mod->setSavedValue<bool>("colors", m_colors);
    mod->setSavedValue<bool>("shade", m_shade);
    mod->setSavedValue<bool>("wire", m_wire);
    mod->setSavedValue<bool>("blocks_v2", m_blockMode);
}

bool ImporterPopup::init(LevelEditorLayer* editor) {
    if (!Popup::init(W, H)) return false;
    m_editor = editor;
    this->setTitle("3D Importer");

    // Remembered settings from last time.
    auto mod = Mod::get();
    m_sizeBlocks = static_cast<int>(mod->getSavedValue<int64_t>("size", 20));
    m_yawDeg = static_cast<int>(mod->getSavedValue<int64_t>("yaw", 25));
    m_pitchDeg = static_cast<int>(mod->getSavedValue<int64_t>("pitch", -15));
    m_groupStart = static_cast<int>(mod->getSavedValue<int64_t>("group", mod->getSettingValue<int64_t>("group-start")));
    m_maxDots = static_cast<int>(mod->getSavedValue<int64_t>("maxdots", 2000));
    m_persp = mod->getSavedValue<bool>("persp", true);
    m_grad = mod->getSavedValue<bool>("grad", true);
    m_cull = mod->getSavedValue<bool>("cull", true);
    m_spin = mod->getSavedValue<bool>("spin", true);
    m_colors = mod->getSavedValue<bool>("colors", true);
    m_shade = mod->getSavedValue<bool>("shade", true);
    m_wire = mod->getSavedValue<bool>("wire", true);
    m_blockMode = mod->getSavedValue<bool>("blocks_v2", false);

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

    at(makeBtn("Learn keys", 84, 24, {150, 70, 190}, 0.42f, this, menu_selector(ImporterPopup::onLearn), 31), -168.f, -122.f);
    at(makeBtn("Test trigger", 84, 24, {40, 140, 170}, 0.42f, this, menu_selector(ImporterPopup::onTest), 32), -80.f, -122.f);

    at(makeBtn("Where do files go?", 172, 18, {70, 70, 110}, 0.36f, this, menu_selector(ImporterPopup::onInfo), 33), -125.f, -146.f);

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

    float y = 105.f;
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
    row("Max objects", 11, 12, m_maxLbl);
    row("Start group", 9, 10, m_groupLbl);

    auto toggle = [&](char const* text, float x, float ty, int tag, bool on) {
        auto t = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ImporterPopup::onToggle), 0.5f);
        t->setTag(tag);
        t->toggle(on);
        at(t, x, ty);
        mkLabel(text, 0.34f, x + 14.f, ty);
    };
    toggle("Blocks only", -6.f, -50.f, 27, m_blockMode);
    toggle("Perspective", 102.f, -50.f, 20, m_persp);
    toggle("Colors", -6.f, -71.f, 24, m_colors);
    toggle("Shading", 102.f, -71.f, 25, m_shade);
    toggle("Cull back", -6.f, -92.f, 22, m_cull);
    toggle("Auto-spin", 102.f, -92.f, 23, m_spin);
    toggle("Gradients", -6.f, -113.f, 21, m_grad);
    toggle("Wireframe", 102.f, -113.f, 26, m_wire);

    at(makeBtn("Import to Editor", 200, 34, kGreen, 0.55f, this, menu_selector(ImporterPopup::onImport), 30), 98.f, -142.f);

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
    m_scanLog.clear();

    for (auto const& dir : searchDirs()) {
        std::error_code e1;
        std::string d = dir.string();
        if (!std::filesystem::is_directory(dir, e1)) {
            m_scanLog += "- " + d + "\n    not found / not readable" + (e1 ? " (" + e1.message() + ")" : "") + "\n";
            continue;
        }
        int count = 0;
        for (auto it = std::filesystem::directory_iterator(dir, e1);
             !e1 && it != std::filesystem::directory_iterator(); it.increment(e1)) {
            std::error_code e2;
            if (!it->is_regular_file(e2) || !isModelFile(it->path())) continue;
            auto t = std::filesystem::last_write_time(it->path(), e2);
            found.emplace_back(t, it->path());
            count++;
        }
        m_scanLog += "- " + d + "\n    " + std::to_string(count) + " model file(s)" +
                     (e1 ? " (stopped: " + e1.message() + ")" : "") + "\n";
    }
    // Newest first, so the file you just exported from Blender is the first one.
    std::sort(found.begin(), found.end(), [](auto const& a, auto const& b) { return a.first > b.first; });

    m_files.clear();
    for (auto& f : found) m_files.push_back(f.second);

    // Best-effort sample file (the built-in cube is used if there are no files at all).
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
    m_builtin = false;
    std::string err;
    g3d::Model model;

    if (!m_files.empty()) {
        if (g3d::loadModel(m_files[m_fileIdx], model, err)) {
            m_model = std::move(model);
            m_hasModel = true;
            return;
        }
        alertBox("3D Importer", "Couldn't load " + m_files[m_fileIdx].filename().string() + ":\n" + err +
                                "\n\nShowing the built-in cube instead. Tap 'Where do files go?' for help.");
    }

    // Nothing usable on disk: use the cube that is built into the mod (needs no files at all).
    std::istringstream in(g3d::sampleCube());
    if (g3d::loadModelStream(in, ".gd3d", {}, "built-in cube", model, err)) {
        m_model = std::move(model);
        m_hasModel = true;
        m_builtin = true;
    }
}

void ImporterPopup::changeFile(int dir) {
    if (m_files.empty()) return;
    int n = static_cast<int>(m_files.size());
    m_fileIdx = ((m_fileIdx + dir) % n + n) % n;
    this->loadCurrent();
}

void ImporterPopup::rebuildWork() {
    if (!m_hasModel) { m_work = g3d::Model{}; m_blockSrc = g3d::Model{}; return; }
    m_blockSrc = g3d::simplify(m_model, 20000); // keeps Blocks mode fast on huge files
    // Never ask for more dots than there are free group IDs (GD stops at 9999).
    int cap = std::min(m_maxDots, 10000 - m_groupStart);
    cap = std::max(cap, 4);
    m_work = g3d::simplify(m_model, cap);
}

void ImporterPopup::refresh() {
    this->rebuildWork();

    std::string name = m_builtin ? "built-in cube" : (m_files.empty() ? "none" : m_files[m_fileIdx].filename().string());
    m_fileLbl->setString(name.c_str());
    m_fileLbl->limitLabelWidth(70.f, 0.45f, 0.1f);
    m_sizeLbl->setString(std::to_string(m_sizeBlocks).c_str());
    m_yawLbl->setString(std::to_string(m_yawDeg).c_str());
    m_pitchLbl->setString(std::to_string(m_pitchDeg).c_str());
    m_maxLbl->setString(std::to_string(m_maxDots).c_str());
    m_groupLbl->setString(std::to_string(m_groupStart).c_str());

    if (m_hasModel && m_blockMode) {
        m_blocks = this->makeBlocks();
        std::string s = "Blocks " + std::to_string(m_blocks.rects.size()) + " | Cols " +
                        std::to_string(m_blocks.palette.size()) + " | Grid " + std::to_string(m_blocks.grid);
        m_statsLbl->setString(s.c_str());
        m_statsLbl->limitLabelWidth(172.f, 0.3f, 0.1f);
        m_statsLbl->setColor(kNeon);
        this->drawPreview();
        return;
    }

    if (m_hasModel) {
        auto plan = this->makePlan();
        std::string s = "Dots " + std::to_string(plan.used.size());
        if (m_work.verts.size() < m_model.verts.size()) s += " (of " + std::to_string(m_model.verts.size()) + ")";
        s += " | Grads " + std::to_string(plan.grads.size());
        if (!plan.palette.empty()) s += " | Cols " + std::to_string(plan.palette.size());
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
    if (m_spin && m_hasModel && !m_blockMode) {
        m_spinDeg += dt * 40.f;
        if (m_spinDeg > 360.f) m_spinDeg -= 360.f;
        this->drawPreview();
    }
}

void ImporterPopup::drawPreview() {
    m_draw->clear();
    if (!m_hasModel) return;

    if (m_blockMode) {
        // Exactly what the import will place: stretched vanilla blocks.
        float k = 58.f / std::max(1.f, m_sizeBlocks * 30.f);
        size_t cnt = std::min<size_t>(m_blocks.rects.size(), 5000);
        for (size_t i = 0; i < cnt; i++) {
            auto const& r = m_blocks.rects[i];
            if (r.pal < 0 || r.pal >= static_cast<int>(m_blocks.palette.size())) continue;
            auto const& col = m_blocks.palette[r.pal];
            float x0 = (r.x - r.w * 0.5f) * k, x1 = (r.x + r.w * 0.5f) * k;
            float y0 = (r.y - r.h * 0.5f) * k, y1 = (r.y + r.h * 0.5f) * k;
            CCPoint pts[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
            ccColor4F fill{col.r, col.g, col.b, 1.f};
            m_draw->drawPolygon(pts, 4, fill, 0.f, fill);
        }
        return;
    }

    auto view = makeView(62.f, m_spin ? m_spinDeg : 0.f);
    auto const& vs = m_work.verts;
    std::vector<g3d::P2> p(vs.size());
    for (size_t i = 0; i < vs.size(); i++) p[i] = g3d::project(vs[i], view);

    if ((m_colors || m_shade) && !m_work.faces.empty()) {
        // Filled preview, painter's order (far faces first), same colours the import will use.
        struct Item { float z; int face; };
        std::vector<Item> items;
        items.reserve(m_work.faces.size());
        for (size_t fi = 0; fi < m_work.faces.size(); fi++) {
            auto const& f = m_work.faces[fi];
            if (m_cull && g3d::signedArea(f, p) <= 0.f) continue;
            float z = 0.f;
            for (int k = 0; k < f.n; k++) z += p[f.idx[k]].z;
            items.push_back({z / f.n, static_cast<int>(fi)});
        }
        std::sort(items.begin(), items.end(), [](Item const& a, Item const& b) { return a.z < b.z; });
        size_t first = items.size() > 2500 ? items.size() - 2500 : 0; // keep the nearest 2500
        for (size_t i = first; i < items.size(); i++) {
            auto const& f = m_work.faces[items[i].face];
            auto col = g3d::faceColor(m_work, f, view, m_colors, m_shade);
            CCPoint pts[4];
            for (int k = 0; k < f.n; k++) pts[k] = CCPoint(p[f.idx[k]].x, p[f.idx[k]].y);
            ccColor4F fill{col.r, col.g, col.b, 1.f};
            ccColor4F edge{col.r * 0.6f, col.g * 0.6f, col.b * 0.6f, 0.8f};
            m_draw->drawPolygon(pts, static_cast<unsigned int>(f.n), fill, 0.4f, edge);
        }
        return;
    }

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
        case 24: m_colors = !m_colors; break;
        case 25: m_shade = !m_shade; break;
        case 26: m_wire = !m_wire; break;
        case 27: m_blockMode = !m_blockMode; break;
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

    if (m_blockMode) {
        auto bp = this->makeBlocks();
        if (bp.rects.empty()) { alertBox("3D Importer", "Nothing visible to build. Try turning Cull back off."); return; }
        auto win2 = CCDirector::get()->getWinSize();
        auto c2 = m_editor->m_objectLayer->convertToNodeSpace(ccp(win2.width / 2.f, win2.height / 2.f));
        std::string bstr = g3d::buildBlockString(bp, c2.x, c2.y, readKeys());
        m_editor->createObjectsFromString(bstr, true, true);
        int first = readKeys().colorChannelStart;
        alertBox("3D Importer",
                 "Built the model from " + std::to_string(bp.rects.size()) + " plain blocks using " +
                 std::to_string(bp.palette.size()) + " colors (channels " + std::to_string(first) + "-" +
                 std::to_string(first + static_cast<int>(bp.palette.size()) - 1) +
                 ").\nThe color triggers sit left of the model: start the level to the left of them to see colors.");
        return;
    }

    auto plan = this->makePlan();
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
             std::to_string(m_groupStart + dots - 1) + ").\n" +
             (plan.palette.empty() ? std::string() :
                 std::to_string(plan.palette.size()) + " colors on channels " + std::to_string(readKeys().colorChannelStart) + "-" +
                 std::to_string(readKeys().colorChannelStart + static_cast<int>(plan.palette.size()) - 1) + " (color triggers sit left of the gradients).\n") +
             "The triggers sit just left of the model. Run the level from there so they fire.");
}

void ImporterPopup::onLearn(CCObject*) {
    if (!m_editor || !m_editor->m_editorUI) return;
    auto sel = m_editor->m_editorUI->getSelectedObjects();
    if (!sel || sel->count() == 0) {
        alertBox("Learn keys",
                 "This lets the mod copy the exact settings from real objects, so nothing is guessed.\n\n"
                 "1) Place ONE Gradient trigger: Vertex Mode ON, corner groups BL/BR/TL/TR = 1001/1002/1003/1004, "
                 "and its two colors = channels 701 and 702.\n"
                 "2) Optional but best: also place a second Gradient trigger with Vertex Mode OFF.\n"
                 "3) Optional: select any object you want as the dot (a small block works).\n"
                 "Select them all, then tap Learn again.");
        return;
    }

    auto mod = Mod::get();
    std::string report;
    std::vector<KV> grads;
    std::string dotId;
    for (unsigned i = 0; i < sel->count() && i < 6; i++) {
        auto obj = static_cast<GameObject*>(sel->objectAtIndex(i));
        std::string str(obj->getSaveString(m_editor));
        KV kv = splitKV(str);
        report += "[" + std::to_string(i + 1) + "] " + str + "\n";
        std::string id = valueOf(kv, "1");
        if (id == "2903") grads.push_back(kv);
        else if (dotId.empty() && !id.empty()) dotId = id;
    }

    std::string learned;
    if (!dotId.empty()) {
        mod->setSavedValue<int64_t>("L_dot", std::atoi(dotId.c_str()));
        learned += "dot object ID = " + dotId + "\n";
    }
    if (!grads.empty()) {
        KV const& g = grads[0];
        int bl = keyWithValue(g, "1001"), br = keyWithValue(g, "1002");
        int tl = keyWithValue(g, "1003"), tr = keyWithValue(g, "1004");
        if (bl && br && tl && tr) {
            mod->setSavedValue<int64_t>("L_bl", bl); mod->setSavedValue<int64_t>("L_br", br);
            mod->setSavedValue<int64_t>("L_tl", tl); mod->setSavedValue<int64_t>("L_tr", tr);
            learned += "corner keys BL/BR/TL/TR = " + std::to_string(bl) + "/" + std::to_string(br) + "/" +
                       std::to_string(tl) + "/" + std::to_string(tr) + "\n";
        } else {
            learned += "corner keys: not found (set the 4 corner groups to 1001-1004)\n";
        }
        int c1 = keyWithValue(g, "701"), c2 = keyWithValue(g, "702");
        if (c1 && c2) {
            mod->setSavedValue<int64_t>("L_c1", c1); mod->setSavedValue<int64_t>("L_c2", c2);
            learned += "gradient color keys = " + std::to_string(c1) + "/" + std::to_string(c2) + "\n";
        } else {
            learned += "color keys: not found (set colors to channels 701 and 702)\n";
        }
        // Vertex mode key = a key that is on in the Vertex-Mode trigger but absent from the plain one.
        int vm = 0;
        if (grads.size() >= 2) {
            int count = 0;
            for (auto const& p : g) {
                if (p.second != "1") continue;
                bool inOther = false;
                for (auto const& q : grads[1]) if (q.first == p.first) inOther = true;
                if (!inOther) { vm = std::atoi(p.first.c_str()); count++; }
            }
            if (count != 1) vm = 0;
        }
        if (vm) {
            mod->setSavedValue<int64_t>("L_vm", vm);
            learned += "vertex mode key = " + std::to_string(vm) + "\n";
        } else {
            learned += "vertex mode key: add a second gradient trigger with Vertex Mode OFF and select both\n";
        }
    }
    if (learned.empty()) learned = "Nothing to learn from this selection.\n";

    alertBox("Learn keys", "Saved:\n" + learned + "\nWhat I read:\n" + report);
}

// Drops a tiny known-good demo into the editor using the CURRENT keys: 4 dots (groups 1001-1004),
// two color triggers (red / blue) and one vertex-mode gradient trigger. If the keys are right you
// get a red-to-blue square when you play from the left of it.
void ImporterPopup::onTest(CCObject*) {
    if (!m_editor) return;
    auto k = readKeys();
    auto win = CCDirector::get()->getWinSize();
    auto c = m_editor->m_objectLayer->convertToNodeSpace(ccp(win.width / 2.f, win.height / 2.f));
    int c1 = 701, c2 = 702;

    std::string s;
    char buf[300];
    std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,7,255,8,40,9,40,10,0,23,%d,35,1;", k.colorTrigId, c.x - 200.f, c.y + 40.f, c1);
    s += buf;
    std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,7,40,8,80,9,255,10,0,23,%d,35,1;", k.colorTrigId, c.x - 200.f, c.y + 70.f, c2);
    s += buf;
    float ox[4] = {-60.f, 60.f, -60.f, 60.f}; // BL, BR, TL, TR
    float oy[4] = {-60.f, -60.f, 60.f, 60.f};
    for (int i = 0; i < 4; i++) {
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,57,%d;", k.dotId, c.x + ox[i], c.y + oy[i], 1001 + i);
        s += buf;
    }
    std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,%d,1001,%d,1002,%d,1003,%d,1004,%d,1,%d,%d,%d,%d;",
                  k.gradId, c.x - 150.f, c.y, k.corner[0], k.corner[1], k.corner[2], k.corner[3], k.vertexMode,
                  k.gradColor1, c1, k.gradColor2, c2);
    s += buf;
    m_editor->createObjectsFromString(s, true, true);

    alertBox("Test trigger",
             "Placed 4 dots, 2 color triggers and 1 gradient trigger in the middle of your view.\n\n"
             "Tap the gradient trigger and check: Vertex Mode is ON and the four corners show groups 1001-1004.\n"
             "Then play from the left: you should see a red-to-blue square.\n\n"
             "Wrong or missing? Fix that trigger by hand, select it and tap Learn keys.");
}

void ImporterPopup::onInfo(CCObject*) {
    std::string msg;
    msg += "PUT YOUR .obj FILES HERE:\n" + modelsDir().string() + "\n\n";
#if defined(GEODE_IS_ANDROID)
    msg += "(Android: open your file manager, go to Android > media > com.geode.launcher > save, "
           "and look for the folder above. Android blocks games from reading Downloads, so copy "
           "the .obj (and its .mtl) here instead.)\n\n";
#else
    msg += "(Your Downloads folder is also checked.)\n\n";
#endif
    msg += "Folders I looked in:\n" + m_scanLog;
    msg += "\nShowing: " + (m_builtin ? std::string("the built-in cube") :
            (m_files.empty() ? std::string("nothing") : m_files[m_fileIdx].string()));
    msg += "\nThen tap R in the importer to rescan.";
    alertBox("Where do files go?", msg);
}
