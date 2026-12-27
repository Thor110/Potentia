// Sieve CLI — every model there is to use here (see model_catalogue.hpp).
#include "cli/model_catalogue.hpp"

#include "cli/depth_run.hpp"
#include "cli/dictionaries.hpp"
#include "cli/diffusion_run.hpp"
#include "cli/train.hpp"
#include "cli/voice.hpp"
#include "sieve/aispace.hpp"
#include "sieve/json.hpp"
#include "sieve/paths.hpp"
#include "sieve/safetensors.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace sieve::cli {

namespace fs = std::filesystem;

namespace {
std::string read_file(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

std::vector<fs::path> sorted_entries(const fs::path& dir)
{
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) out.push_back(it->path());
    std::sort(out.begin(), out.end());
    return out;
}

std::string shape_of(const AiShape& s)
{
    return std::to_string(s.layers) + (s.layers == 1 ? " layer" : " layers") + " of width " + std::to_string(s.width) + ", " +
           std::to_string(s.bits) + "-bit weights";
}
} // namespace

const char* kind_name(CatalogueModel::Kind k)
{
    switch (k)
    {
    case CatalogueModel::Kind::Chat: return "chat";
    case CatalogueModel::Kind::Text: return "text";
    case CatalogueModel::Kind::Picture: return "picture";
    case CatalogueModel::Kind::Melody: return "melody";
    case CatalogueModel::Kind::Depth: return "depth";
    case CatalogueModel::Kind::Voice: return "voice";
    }
    return "";
}

bool is_text_run(const fs::path& path)
{
    std::error_code ec;
    return fs::is_regular_file(path / "training.ini", ec) || (path.extension() == ".sieve" && fs::is_regular_file(path, ec));
}

CatalogueModel look_at_model(const fs::path& path)
{
    CatalogueModel m;
    m.path = path;
    m.name = u8(path.filename());
    try
    {
        if (is_text_run(path))
        {
            m.kind = CatalogueModel::Kind::Text;
            const TrainingRun run = load_training_run(path);
            m.name = u8(path.stem());
            m.what = shape_of(run.recipe.shape) + ", trained in the harness";
            if (!run.result) m.trouble = "not trained yet (the AI Training Harness trains it)";
            return m;
        }
        // Its family first: a model Sieve does not run is said to be that, whatever else it lacks.
        json::Value config;
        std::error_code ec;
        if (fs::is_regular_file(path / "config.json", ec)) config = json::parse(read_file(path / "config.json"));
        if (const json::Value* type = config.is_object() ? config.find("model_type") : nullptr; type && type->is_string() && type->string() != "llama")
        {
            m.trouble = "a model of the " + type->string() + " family: Sieve runs the llama family only, so far";
            return m;
        }
        std::string missing;
        for (const char* f : {"config.json", "model.safetensors", "tokenizer.json"})
            if (!fs::is_regular_file(path / f, ec)) missing += (missing.empty() ? "" : ", ") + std::string(f);
        if (!missing.empty())
        {
            m.trouble = "it lacks " + missing + " (a model folder holds config.json, model.safetensors and tokenizer.json)";
            for (const fs::path& p : sorted_entries(path))
                if (p.extension() == ".gguf") m.trouble = "a GGUF file: Sieve reads safetensors only, so far";
                else if (p.filename() == "model.safetensors.index.json") m.trouble = "its weights are in several files: Sieve reads one model.safetensors, so far";
            return m;
        }
        m.what = safetensors::llama_summary(config);
        const uintmax_t size = fs::file_size(path / "model.safetensors", ec);
        if (!ec) m.what += ", " + std::to_string((size + 500'000) / 1'000'000) + " MB";
    }
    catch (const std::exception& ex)
    {
        m.trouble = ex.what();
    }
    return m;
}

std::vector<CatalogueModel> model_catalogue(const std::vector<fs::path>& known, const std::vector<fs::path>& run_dirs)
{
    std::vector<CatalogueModel> out;
    std::error_code ec;
    auto add = [&](CatalogueModel m) {
        for (const CatalogueModel& o : out)
            if (o.path == m.path || (fs::exists(o.path, ec) && fs::exists(m.path, ec) && fs::equivalent(o.path, m.path, ec))) return;
        out.push_back(std::move(m));
    };
    for (const fs::path& p : known)
        if (!p.empty())
        {
            if (fs::exists(p, ec)) add(look_at_model(p));
            else add({CatalogueModel::Kind::Chat, u8(p.filename()), p, "", "no longer there: " + u8(p)});
        }
    // Folders dropped into chat-models beside the programs, or in data/ of a source tree.
    std::vector<fs::path> places;
    if (const fs::path exe = install_dir(); !exe.empty()) places.push_back(exe / "chat-models");
    places.push_back(fs::path("chat-models"));
    places.push_back(fs::path("data") / "chat-models");
    for (const fs::path& d : places)
        for (const fs::path& p : sorted_entries(d))
            if (fs::is_directory(p, ec)) add(look_at_model(p));
    // The harness's runs. As everywhere, a name in an earlier folder hides the same name in a later one.
    std::vector<std::string> names;
    std::vector<CatalogueModel> runs;
    for (const fs::path& d : run_dirs)
    {
        std::vector<std::string> here;
        for (const fs::path& p : sorted_entries(d))
        {
            const std::string name = u8(p.stem());
            if (std::find(names.begin(), names.end(), name) != names.end()) continue;
            CatalogueModel m;
            m.path = p;
            m.name = u8(p.filename());
            try
            {
                if (is_text_run(p)) m = look_at_model(p);
                else if (is_diffusion_run(p))
                {
                    const DiffusionRun r = load_diffusion_run(p);
                    m.kind = r.recipe.audio() ? CatalogueModel::Kind::Melody : CatalogueModel::Kind::Picture;
                    m.what = shape_of(r.recipe.train.shape);
                    if (!r.result) m.trouble = "not trained yet (the AI Training Harness trains it)";
                }
                else if (is_depth_run(p))
                {
                    const DepthRun r = load_depth_run(p);
                    m.kind = CatalogueModel::Kind::Depth;
                    m.what = shape_of(r.recipe.train.shape);
                    if (!r.result) m.trouble = "not trained yet (the AI Training Harness trains it)";
                }
                else continue;
            }
            catch (const std::exception& ex)
            {
                m.trouble = ex.what();
            }
            here.push_back(name);
            runs.push_back(std::move(m));
        }
        names.insert(names.end(), here.begin(), here.end());
    }
    std::stable_sort(runs.begin(), runs.end(), [](const CatalogueModel& a, const CatalogueModel& b) { return a.kind < b.kind; });
    for (CatalogueModel& m : runs) add(std::move(m));
    for (const auto& [name, folder] : Voice::all())
        add({CatalogueModel::Kind::Voice, name, folder, "speech joined from recordings", ""});
    return out;
}

ModelFolder load_chat_model(const fs::path& path, unsigned threads)
{
    if (!is_text_run(path)) return load_model_folder(path, threads);
    const TrainingRun run = load_training_run(path);
    if (!run.result) throw std::invalid_argument("the run " + u8(path.stem()) + " has not been trained");
    const AiSpace space(run.recipe.shape, "sieve");
    const auto digits = space.digits_at(space.parse(training::Result::parse(*run.result).final_address), AddressMode::Positional);
    ModelFolder m;
    m.name = u8(path.stem());
    m.tokenizer = std::make_unique<llm::Tokenizer>(json::parse(AiSpace::tokenizer_json()));
    m.model = std::make_unique<llm::Model>(space.config(), space.tensors_of(digits), threads ? threads : 1);
    return m;
}

} // namespace sieve::cli
