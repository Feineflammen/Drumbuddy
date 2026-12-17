#include "core/kit.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace drumbuddy {
namespace {
void require(bool ok, const std::string& message) { if (!ok) throw std::runtime_error(message); }
bool first(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }
bool part(char c) { return first(c) || c == '_' || c == '-'; }
std::string id(const Json& v) {
    auto s = v.text(); require(!s.empty() && s.size() <= 64 && first(s[0]) && std::all_of(s.begin(), s.end(), part), "Ungueltige ID: " + s); return s;
}
std::string text(const Json& v) { auto s = v.text(); auto n = utf8Length(s); require(n >= 1 && n <= 256, "Anzeigetext muss 1..256 Zeichen haben"); return s; }
void unique(std::set<std::string>& ids, const std::string& s) { require(ids.insert(s).second, "Doppelte ID: " + s); }
double number(const Json& v, double lo, double hi) { auto n = v.numeric(); require(n >= lo && n <= hi, "Zahl ausserhalb des Bereichs"); return n; }
double optionalNumber(const Json& v, const char* field, double lo, double hi, double fallback) { auto p = v.find(field); return p ? number(*p, lo, hi) : fallback; }
void optionalText(const Json& v, const char* field) { if (auto p = v.find(field)) text(*p); }
void samplePath(const std::string& s) {
    require(s.size() <= 512 && s.compare(0, 8, "samples/") == 0 && s.size() > 12 && s.substr(s.size()-4) == ".wav", "Ungueltiger Samplepfad: " + s);
    auto base = s.substr(8, s.size()-12); std::size_t start = 0;
    for (;;) { auto end = base.find('/', start); auto segment = base.substr(start, end == std::string::npos ? end : end-start);
        require(!segment.empty() && first(segment[0]) && std::all_of(segment.begin(), segment.end(), part), "Unsicherer Samplepfad: " + s);
        if (end == std::string::npos) break; start = end + 1;
    }
}
// Enforce spelling even on case-insensitive Windows filesystems; canonical
// resolution then also prevents directory junction/symlink escapes.
std::filesystem::path safePath(const std::filesystem::path& root, const std::string& relative) {
    auto p = root;
    for (const auto& segment : std::filesystem::path(relative)) {
        bool exact = false;
        for (const auto& entry : std::filesystem::directory_iterator(p)) if (entry.path().filename().u8string() == segment.u8string()) { exact = true; break; }
        require(exact, "Sample fehlt oder Gross-/Kleinschreibung falsch: " + relative); p /= segment;
    }
    auto resolved = std::filesystem::canonical(p); auto rel = resolved.lexically_relative(root);
    require(!rel.empty() && !rel.is_absolute() && *rel.begin() != ".." && std::filesystem::is_regular_file(resolved), "Sample ausserhalb des Kits: " + relative);
    return resolved;
}
}
std::unique_ptr<Kit> parseKit(const Json& m) {
    require(m.at("format").text() == "drumbuddy-kit", "Kitformat nicht unterstuetzt");
    require(m.at("format_version").integer(1, 1) == 1, "Kitversion nicht unterstuetzt");
    auto k = std::make_unique<Kit>(); k->routes.fill(-1);
    k->id = id(m.at("kit_id")); k->name = text(m.at("kit_name"));
    optionalText(m, "kit_version"); optionalText(m, "set_name"); if (auto p = m.find("set_id")) id(*p);
    const auto& audio = m.at("audio"); k->rate = audio.at("sample_rate").integer(8000, 192000);
    k->bits = audio.at("bit_depth").integer(16, 32); require(k->bits == 16 || k->bits == 24 || k->bits == 32, "Ungueltige PCM-Bittiefe");
    k->channels = audio.at("channels").integer(1, 2);
    std::set<std::string> features, needed, groups, instrumentIds, sampleIds;
    if (auto p = m.find("features")) for (const auto& f : p->items()) {
        auto s = id(f); unique(features, s); require(s == "velocity_layers" || s == "round_robin" || s == "choke_groups", "Erforderliches Feature nicht unterstuetzt: " + s);
    }
    if (auto d = m.find("defaults")) {
        d->requireObject(); k->masterDb = optionalNumber(*d, "master_gain_db", -96, 24, 0);
        if (auto p = d->find("round_robin_mode")) require(p->text() == "sequential", "RR-Modus nicht unterstuetzt");
    }
    if (auto source = m.find("source")) {
        source->requireObject(); optionalText(*source, "generator"); optionalText(*source, "generator_version");
        if (auto p = source->find("processing_file")) require(p->text() == "processing.json", "Ungueltiger Processingverweis");
        if (auto p = source->find("export_scope")) require(p->text() == "partial" || p->text() == "complete", "Ungueltiger Exportumfang");
    }
    if (auto g = m.find("choke_groups")) for (const auto& v : g->items()) {
        ChokeGroup c; c.id = id(v.at("id")); unique(groups, c.id); c.fadeMs = number(v.at("fade_ms"), 0, 1000);
        require(c.fadeMs > 0, "Choke-Fade muss positiv sein"); k->groups.push_back(std::move(c)); needed.insert("choke_groups");
    }
    for (const auto& v : m.at("instruments").items(true)) {
        require(k->instruments.size() < kMaxInstruments, "Maximal 128 Instrumente unterstuetzt");
        Instrument inst; inst.id = id(v.at("instrument_id")); unique(instrumentIds, inst.id); inst.name = text(v.at("display_name")); optionalText(v, "size");
        if (auto d = v.find("defaults")) { d->requireObject(); inst.gain = optionalNumber(*d, "gain_db", -96, 24, 0); inst.pan = optionalNumber(*d, "pan", -1, 1, 0); }
        std::set<std::string> artIds; std::set<int> notes;
        for (const auto& a : v.at("articulations").items(true)) {
            Articulation art; art.instrument = k->instruments.size(); art.id = id(a.at("articulation_id")); unique(artIds, art.id); art.name = text(a.at("display_name"));
            const auto& midi = a.at("midi"); art.note = midi.at("note").integer(0, 127); notes.insert(art.note);
            if (auto p = midi.find("channel"); p && p->type != Json::Type::Null) art.channel = p->integer(1, 16);
            for (int ch = 1; ch <= 16; ++ch) if (!art.channel || ch == art.channel) {
                auto& route = k->routes[(ch-1)*128 + art.note]; require(route == -1, "Doppelte MIDI-Zuordnung"); route = static_cast<int>(k->articulations.size());
            }
            if (auto p = a.find("choke_group"); p && p->type != Json::Type::Null) {
                auto group = id(*p); auto it = std::find_if(k->groups.begin(), k->groups.end(), [&](const auto& g) { return g.id == group; });
                require(it != k->groups.end(), "Unbekannte Choke-Gruppe: " + group); art.choke = static_cast<int>(it-k->groups.begin()); needed.insert("choke_groups");
            }
            std::set<std::string> layerIds; std::array<bool,128> covered{};
            for (const auto& l : a.at("velocity_layers").items(true)) {
                Layer layer; layer.id = id(l.at("velocity_id")); unique(layerIds, layer.id); optionalText(l, "display_name");
                layer.low = l.at("velocity_min").integer(1, 127); layer.high = l.at("velocity_max").integer(1, 127); require(layer.low <= layer.high, "Umgekehrter Velocitybereich");
                for (int vel = layer.low; vel <= layer.high; ++vel) { require(!covered[vel], "Velocitybereiche ueberlappen"); covered[vel] = true; }
                for (const auto& s : l.at("samples").items(true)) {
                    KitSample sample; sample.id = id(s.at("sample_id")); unique(sampleIds, sample.id);
                    require(sampleIds.size() <= 65536, "Maximal 65536 Sampleeintraege unterstuetzt");
                    sample.file = s.at("file").text(); samplePath(sample.file); sample.rr = s.at("round_robin").integer(1, 65535);
                    if (auto p = s.find("channels")) p->integer(1, 2);
                    if (auto p = s.find("frames")) { auto n = p->numeric(); require(n >= 1 && n <= 9007199254740991.0 && std::floor(n) == n, "Ungueltige Framezahl"); }
                    if (auto p = s.find("sha256")) { auto h = p->text(); require(h.size() == 64 && std::all_of(h.begin(), h.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }), "Ungueltiger SHA-256"); }
                    layer.samples.push_back(std::move(sample));
                }
                std::sort(layer.samples.begin(), layer.samples.end(), [](const auto& x, const auto& y) { return x.rr < y.rr; });
                for (std::size_t i = 0; i < layer.samples.size(); ++i) require(layer.samples[i].rr == static_cast<int>(i+1), "RR-Indizes muessen 1..N sein");
                if (layer.samples.size() > 1) needed.insert("round_robin");
                art.layers.push_back(k->layers.size()); k->layers.push_back(std::move(layer));
            }
            require(std::all_of(covered.begin()+1, covered.end(), [](bool b) { return b; }), "Velocitybereich muss 1..127 abdecken");
            if (art.layers.size() > 1) needed.insert("velocity_layers");
            inst.articulations.push_back(k->articulations.size()); k->articulations.push_back(std::move(art));
        }
        if (auto p = v.find("midi")) require(notes.count(p->at("default_note").integer(0,127)) != 0, "default_note hat keine explizite Artikulation");
        k->instruments.push_back(std::move(inst));
    }
    for (const auto& f : needed) require(features.count(f) != 0, "Erforderliche Featuredeklaration fehlt: " + f);
    // Stable parameter slots for an unchanged set of IDs, even if manifest
    // arrays are reordered. Runtime selection uses explicit routes and RR.
    std::sort(k->instruments.begin(), k->instruments.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    for (std::size_t i=0;i<k->instruments.size();++i) for(auto a:k->instruments[i].articulations) k->articulations[a].instrument=i;
    return k;
}
std::unique_ptr<Kit> loadKit(const std::filesystem::path& path, const std::atomic<bool>* cancel) {
    auto manifestPath = std::filesystem::is_directory(path) ? path / "kit.json" : path;
    manifestPath = std::filesystem::canonical(manifestPath); auto root = manifestPath.parent_path();
    auto bytes = readFile(manifestPath, 16*1024*1024); auto m = parseJson(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    auto k = parseKit(m); k->path = manifestPath.u8string();
    // Metadata by sample ID, independent of array order. Files are deduplicated.
    std::map<std::string, const Json*> meta;
    for (const auto& i : m.at("instruments").items()) for (const auto& a : i.at("articulations").items()) for (const auto& l : a.at("velocity_layers").items()) for (const auto& s : l.at("samples").items()) meta.emplace(s.at("sample_id").text(), &s);
    std::map<std::string, std::pair<std::size_t,std::string>> loaded;
    for (auto& layer : k->layers) for (auto& sample : layer.samples) {
        if (cancel && cancel->load()) throw std::runtime_error("Laden abgebrochen");
        auto it = loaded.find(sample.file);
        if (it == loaded.end()) {
            auto file = safePath(root, sample.file); auto raw = readFile(file, 512ull*1024*1024);
            // Bound decoded allocation before decoding (16-bit -> float doubles size).
            require(k->decodedBytes + raw.size()*2 <= 2ull*1024*1024*1024, "Kit benoetigt mehr als 2 GiB Samplespeicher");
            auto audio = decodeWav(raw, true); auto hash = sha256(raw);
            k->decodedBytes += audio.pcm.size()*sizeof(float); k->longestSeconds = std::max(k->longestSeconds, double(audio.frames())/audio.sampleRate);
            auto index = k->audio.size(); k->audio.push_back(std::move(audio)); it = loaded.emplace(sample.file, std::make_pair(index, std::move(hash))).first;
        }
        sample.data = it->second.first; const auto& s = *meta.at(sample.id); const auto& audio = k->audio[sample.data];
        const int channels = s.find("channels") ? s.at("channels").integer(1,2) : k->channels;
        require(audio.sampleRate == static_cast<unsigned>(k->rate) && audio.bits == k->bits && audio.channels == channels, "WAV-Format stimmt nicht mit kit.json ueberein: " + sample.file);
        if (auto p = s.find("frames")) require(p->numeric() == static_cast<double>(audio.frames()), "Framezahl stimmt nicht: " + sample.file);
        if (auto p = s.find("sha256")) require(p->text() == it->second.second, "SHA-256 stimmt nicht: " + sample.file);
    }
    return k;
}
}
