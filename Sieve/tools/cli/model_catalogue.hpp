// Sieve CLI — every model there is to use here, of every kind, in one list (IDEAS 19.313): the model
// folders CHAT can talk with, the training harness's runs (text, pictures, melodies, depth) and the
// voices. Shared by `sieve models --all` and the hallway's CHAT tab.
//
// A model is plugged in by putting its folder in `chat-models` beside the programs (or in data/chat-models),
// or by choosing it from anywhere with CHAT's + menu, which remembers where it is.
#pragma once

#include "cli/model_folder.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace sieve::cli {

struct CatalogueModel
{
    enum class Kind { Chat, Text, Picture, Melody, Depth, Voice } kind = Kind::Chat;
    std::string name;
    std::filesystem::path path;
    std::string what;     // what it is, in a few words: its shape, or how many clips
    std::string trouble;  // why it cannot be used as it is (empty: it can)
    bool usable() const { return trouble.empty(); }
};

// The kind's name, as `sieve models --all` prints it: chat, text, picture, melody, depth, voice.
const char* kind_name(CatalogueModel::Kind k);

// Every model found: the folders in `known` (wherever they are), those in chat-models, the runs in
// `run_dirs`, and the voices; in that order, each folder once. Nothing is loaded: a model folder's
// config.json is read, a run's recipe is.
std::vector<CatalogueModel> model_catalogue(const std::vector<std::filesystem::path>& known, const std::vector<std::filesystem::path>& run_dirs);

// A folder given to CHAT as a model, looked at without loading its weights: what it is, or why Sieve
// cannot run it. A text run of the harness (its folder, or its .sieve) counts too.
CatalogueModel look_at_model(const std::filesystem::path& path);

// Whether `path` is a text run of the harness, rather than a model folder.
bool is_text_run(const std::filesystem::path& path);
// The model of `path`, ready to talk: a model folder (load_model_folder), or a trained text run.
ModelFolder load_chat_model(const std::filesystem::path& path, unsigned threads = 0);

} // namespace sieve::cli
