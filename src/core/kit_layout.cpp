#include "core/kit_layout.h"

#include "core/json.h"
#include "core/wav.h"
#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>

namespace drumbuddy {
namespace {

double number(const Json& value, const char* key, double low, double high) {
    const auto result = value.at(key).numeric();
    if (result < low || result > high) throw std::runtime_error("Layoutwert außerhalb des Bereichs");
    return result;
}

std::filesystem::path safeImage(const std::filesystem::path& root, const std::string& relative) {
    if (relative.empty() || relative.size() > 512 || relative.front() == '/' || relative.front() == '\\' ||
        relative.find('\\') != std::string::npos || relative.find('\0') != std::string::npos)
        throw std::runtime_error("Unsicherer Layout-Bildpfad");
    const auto relativePath = std::filesystem::u8path(relative);
    if (relativePath.is_absolute()) throw std::runtime_error("Absoluter Layout-Bildpfad");
    for (const auto& part : relativePath)
        if (part == "." || part == ".." || part.empty()) throw std::runtime_error("Unsicherer Layout-Bildpfad");
    auto extension = relativePath.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extension != ".png" && extension != ".jpg" && extension != ".jpeg")
        throw std::runtime_error("Layoutbild muss PNG oder JPG sein");
    const auto candidate = std::filesystem::canonical(root / relativePath);
    const auto inside = candidate.lexically_relative(root);
    if (inside.empty() || inside.is_absolute() || *inside.begin() == ".." || !std::filesystem::is_regular_file(candidate))
        throw std::runtime_error("Layout-Bild außerhalb des Kits");
    return candidate;
}

} // namespace

std::optional<KitLayout> loadKitLayout(const std::filesystem::path& kitManifest) {
    const auto manifest = std::filesystem::canonical(kitManifest);
    const auto root = manifest.parent_path();
    const auto layoutPath = root / "layout.json";
    if (!std::filesystem::is_regular_file(layoutPath)) return std::nullopt;

    const auto kitBytes = readFile(manifest, 16 * 1024 * 1024);
    const auto kit = parseJson(std::string_view(reinterpret_cast<const char*>(kitBytes.data()), kitBytes.size()));
    std::set<std::string> kitIds;
    for (const auto& instrument : kit.at("instruments").items(true))
        kitIds.insert(instrument.at("instrument_id").text());

    const auto bytes = readFile(layoutPath, 4 * 1024 * 1024);
    const auto json = parseJson(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    json.at("layout_version").integer(1, 1);
    KitLayout result;
    result.canvasWidth = number(json, "canvas_width", 1, 100000);
    result.canvasHeight = number(json, "canvas_height", 1, 100000);
    if (const auto background = json.find("background")) result.background = safeImage(root, background->text());

    std::set<std::string> layoutIds;
    const auto& instruments = json.at("instruments").items(true);
    if (instruments.size() > 128) throw std::runtime_error("Layout enthält zu viele Instrumente");
    for (const auto& value : instruments) {
        KitLayoutItem item;
        item.instrumentId = value.at("instrument_id").text();
        if (!kitIds.count(item.instrumentId)) throw std::runtime_error("Layout-Instrument ist nicht im Kit: " + item.instrumentId);
        if (!layoutIds.insert(item.instrumentId).second) throw std::runtime_error("Doppeltes Layout-Instrument: " + item.instrumentId);
        item.image = safeImage(root, value.at("image").text());
        if (const auto active = value.find("image_active")) item.activeImage = safeImage(root, active->text());
        item.x = number(value, "x", 0, result.canvasWidth);
        item.y = number(value, "y", 0, result.canvasHeight);
        item.width = number(value, "width", 1, result.canvasWidth);
        item.height = number(value, "height", 1, result.canvasHeight);
        if (item.x + item.width > result.canvasWidth + 1e-9 || item.y + item.height > result.canvasHeight + 1e-9)
            throw std::runtime_error("Layout-Instrument ragt aus der Leinwand");
        if (const auto z = value.find("z")) item.z = z->integer(-10000, 10000);
        result.instruments.push_back(std::move(item));
    }
    std::stable_sort(result.instruments.begin(), result.instruments.end(), [](const auto& a, const auto& b) { return a.z < b.z; });
    return result;
}

} // namespace drumbuddy
